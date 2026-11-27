#!/usr/bin/env python3
"""
Hallway pass detector.

Nodes sit along the wall between your room and the corridor. Each reports how
much the WiFi channel is being disturbed. When someone walks past, they hit the
nodes in sequence -- the lag between those bumps gives direction and speed.

    pip install aiohttp
    python motion_server.py        # http://localhost:8080
"""

import asyncio
import json
import socket
import math
import statistics
import time
from collections import deque
from pathlib import Path

from aiohttp import web, WSMsgType

HERE = Path(__file__).parent
CONFIG_PATH = HERE / "config.json"

RATE = 20.0              # frames per second on the shared timeline
FRAME_DT = 1.0 / RATE
BUFFER_FRAMES = 1200     # 60 s of history


def lan_ip():
    """The address other devices on the network should use to reach us.
    Opening a UDP socket toward a public address makes the OS pick the route it
    would actually use; no traffic is sent. More reliable than guessing which of
    several adapters (Ethernet, WSL, Hyper-V, VirtualBox) is the real one."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("8.8.8.8", 80))
        return s.getsockname()[0]
    except OSError:
        return "127.0.0.1"
    finally:
        s.close()


def load_config():
    return json.loads(CONFIG_PATH.read_text())


# --------------------------------------------------------------- signal ----
def smooth(seq, k=5):
    """Boxcar. Takes the jitter off a level trace without shifting its peak."""
    if len(seq) < k:
        return list(seq)
    half = k // 2
    out = []
    for i in range(len(seq)):
        lo, hi = max(0, i - half), min(len(seq), i + half + 1)
        out.append(sum(seq[lo:hi]) / (hi - lo))
    return out


def _standardise(seq):
    n = len(seq)
    mean = sum(seq) / n
    dev = [v - mean for v in seq]
    sd = math.sqrt(sum(v * v for v in dev) / n) or 1e-9
    return [v / sd for v in dev]


def xcorr_lag(a, b, max_lag):
    """Lag in frames that best aligns b onto a.

    Positive means b's bump arrives later, so movement went a -> b.
    Returns (lag, correlation)."""
    A, B = _standardise(a), _standardise(b)
    n = len(A)
    best_lag, best_r = 0, -2.0
    for lag in range(-max_lag, max_lag + 1):
        total, count = 0.0, 0
        for i in range(n):
            j = i + lag
            if 0 <= j < n:
                total += A[i] * B[j]
                count += 1
        if count < n // 3:
            continue
        r = total / count
        if r > best_r:
            best_r, best_lag = r, lag
    return best_lag, best_r


# ----------------------------------------------------------------- node ----
class Node:
    def __init__(self, spec, cfg):
        self.cfg = cfg
        self.id = spec["id"]
        self.name = spec.get("name", spec["id"])
        self.pos = float(spec["pos_m"])
        # Added to the global sensitivity for this node alone. Raise it for a
        # node sitting near a vent, fan, or anything else that moves on its own.
        self.trim = float(spec.get("sensitivity_offset", 0.0))

        self.score = 0.0
        self.level = 0.0
        self.rssi = 0
        self.pkts = 0
        self.last_seen = 0.0

        self.baseline = None
        self.spread = None
        self.calib = None
        self.calib_until = 0.0
        self.ap = ""
        self.roams = 0

    def start_calibration(self, seconds):
        self.calib = []
        self.calib_until = time.time() + seconds
        self.baseline = self.spread = None

    def _finish_calibration(self):
        samples = sorted(s for s in self.calib if s > 0)
        self.calib = None
        n = len(samples)
        if n < 30:
            return
        # Percentiles rather than the median. Movement during calibration only
        # ever raises the score, so the lower tail stays clean even when a large
        # fraction of the window is contaminated -- a median gets dragged up and
        # inflates both the floor and its width, which silently desensitises the
        # node. P40 and P10 sit 1.0283 sigma apart on a normal distribution.
        def pct(q):
            return samples[min(n - 1, max(0, int(q * n)))]
        self.baseline = pct(0.40)
        self.spread = max((pct(0.40) - pct(0.10)) / 1.0283, 1e-6)

    @property
    def threshold(self):
        if self.baseline is None:
            return None
        spread = max(self.spread or 0.0, self.baseline * 0.04, 1e-5)
        return self.baseline + (self.cfg["sensitivity"] + self.trim) * spread

    def update(self, score, pkts, rssi, roamed=False, ap=""):
        now = time.time()
        self.last_seen = now
        self.pkts, self.rssi = pkts, rssi
        self.ap = ap
        if roamed:
            # New mesh point, new radio path. Everything learned is stale.
            self.roams += 1
            self.start_calibration(self.cfg["calibrate_seconds"])
            return

        if score < 0:
            self.level = 0.0
            return

        self.score = score
        if self.calib is not None:
            self.calib.append(score)
            if now >= self.calib_until:
                self._finish_calibration()
            return
        if self.baseline is None:
            self.start_calibration(self.cfg["calibrate_seconds"])
            return

        thr = self.threshold
        self.level = max(0.0, (score - self.baseline) / max(thr - self.baseline, 1e-9))
        if self.level < 0.6:
            self.baseline += 0.002 * (score - self.baseline)

    @property
    def online(self):
        return time.time() - self.last_seen < 2.0

    def snapshot(self):
        return {
            "id": self.id, "name": self.name, "pos": self.pos,
            "level": round(self.level, 3),
            "state": "online" if self.online else "offline",
            "calibrating": self.calib is not None,
            "calib_left": max(0, round(self.calib_until - time.time())) if self.calib else 0,
            "rssi": self.rssi, "pkts": self.pkts, "trim": self.trim,
            "baseline": round(self.baseline, 6) if self.baseline else None,
            "ap": self.ap, "roams": self.roams,
        }


# ------------------------------------------------------------- detector ----
class PassDetector:
    """Watches the whole corridor, cuts out one event at a time, then works out
    which way it went."""

    def __init__(self, nodes, corridor, pass_cfg):
        self.nodes = nodes
        self.p = pass_cfg
        self.corridor = corridor
        self.frames = deque(maxlen=BUFFER_FRAMES)   # (t, {id: level})
        self.in_event = False
        self.start_idx = 0
        self.quiet_since = None
        self.serial = 0
        self.suppressed = 0
        self.gaps = 0

    def tick(self):
        """Sample every node onto the shared 20 Hz grid. Called by a timer, not
        by arriving packets, so node jitter and dropouts don't skew the lags."""
        now = time.time()

        # If the machine slept, or the process was starved, the timeline has a
        # hole in it. Lags are measured in frames, so a hole would corrupt any
        # event spanning it. Throw the buffer away and start clean instead.
        if self.frames and now - self.frames[-1][0] > 0.5:
            gap = now - self.frames[-1][0]
            self.frames.clear()
            self.in_event = False
            self.quiet_since = None
            self.gaps += 1
            print(f"timeline gap of {gap:.0f}s -- buffer reset")
            return None

        levels = {n.id: (n.level if n.online else 0.0) for n in self.nodes}
        self.frames.append((now, levels))
        peak = max(levels.values(), default=0.0)

        if not self.in_event:
            if peak >= self.p["enter_level"]:
                self.in_event = True
                self.start_idx = max(0, len(self.frames) - 12)   # keep a lead-in
                self.quiet_since = None
            return None

        span = (len(self.frames) - self.start_idx) * FRAME_DT
        if peak < self.p["exit_level"]:
            if self.quiet_since is None:
                self.quiet_since = now
            elif now - self.quiet_since >= self.p["exit_seconds"]:
                return self._close()
        else:
            self.quiet_since = None

        if span > self.p["max_duration"]:
            return self._close()
        return None

    def _close(self):
        window = list(self.frames)[self.start_idx:]
        self.in_event = False
        self.quiet_since = None
        if len(window) * FRAME_DT < self.p["min_duration"]:
            return None
        return self._analyse(window)

    def _analyse(self, window):
        t0 = window[0][0]
        duration = (window[-1][0] - t0)
        ordered = sorted(self.nodes, key=lambda n: n.pos)
        series = {n.id: smooth([f[1].get(n.id, 0.0) for f in window]) for n in ordered}

        # Velocity from the lag between each neighbouring pair of nodes.
        max_lag = int(RATE * 6)
        estimates = []
        for a, b in zip(ordered, ordered[1:]):
            gap = b.pos - a.pos
            lag, r = xcorr_lag(series[a.id], series[b.id], min(max_lag, len(window) - 2))
            if lag == 0 or r < self.p["min_correlation"]:
                continue
            v = gap / (lag / RATE)
            if self.p["min_speed"] <= abs(v) <= self.p["max_speed"]:
                estimates.append((v, r))

        # Track: level-weighted centroid frame by frame. Squaring the weights
        # sharpens it so the nearest node dominates.
        track = []
        for k, (t, _) in enumerate(window):
            num = den = 0.0
            for n in ordered:
                w = max(series[n.id][k] - 0.3, 0.0) ** 2
                num += n.pos * w
                den += w
            if den > 0.05:
                track.append({"t": round(t - t0, 2), "x": round(num / den, 3)})

        peak_level = max((max(s) for s in series.values()), default=0.0)
        nearest = max(ordered, key=lambda n: max(series[n.id]))

        # A person walking a corridor disturbs more than one node. A vent, a fan
        # or a swinging door disturbs the one it sits next to and nothing else.
        # If nothing crossed the corridor and only one node ever engaged, this is
        # machinery -- count it, but don't alert on it.
        engaged = sum(1 for n in ordered if max(series[n.id]) >= self.p["engage_level"])
        if not estimates and engaged < self.p["min_nodes"]:
            self.suppressed += 1
            return None

        self.serial += 1
        ev = {
            "serial": self.serial,
            "t": t0,
            "duration": round(duration, 2),
            "peak": round(peak_level, 2),
            "nearest": nearest.name,
            "track": track,
            "ends": self.corridor["ends"],
        }

        if estimates:
            weight = sum(r for _, r in estimates)
            v = sum(vv * r for vv, r in estimates) / weight
            ev.update({
                "kind": "pass",
                "speed": round(abs(v), 2),
                "direction": 1 if v > 0 else -1,
                "from": self.corridor["ends"][0 if v > 0 else 1],
                "to": self.corridor["ends"][1 if v > 0 else 0],
                "confidence": round(min(weight / len(estimates), 1.0), 2),
            })
        elif duration >= self.p["loiter_seconds"]:
            ev.update({"kind": "loiter", "speed": 0.0, "direction": 0,
                       "confidence": 0.0})
        else:
            ev.update({"kind": "unclear", "speed": 0.0, "direction": 0,
                       "confidence": 0.0})
        return ev


# ----------------------------------------------------------------- door ----
class Door:
    """One doorway and the stretch of corridor outside it. Doors are fully
    independent -- separate nodes, separate baselines, separate detector."""

    def __init__(self, spec, cfg):
        self.id = spec["id"]
        self.label = spec["label"]
        self.corridor = spec["corridor"]
        self.nodes = [Node(n, cfg) for n in spec["nodes"]]
        self.detector = PassDetector(self.nodes, self.corridor, cfg["pass"])
        self.latest = None

    def tick(self):
        ev = self.detector.tick()
        if ev:
            ev["door"] = self.id
            ev["door_label"] = self.label
            self.latest = ev
        return ev

    def snapshot(self):
        return {
            "id": self.id,
            "label": self.label,
            "corridor": self.corridor,
            "active": self.detector.in_event,
            "suppressed": self.detector.suppressed,
            "gaps": self.detector.gaps,
            "latest": self.latest,
            "nodes": [n.snapshot() for n in sorted(self.nodes, key=lambda n: n.pos)],
        }


# ------------------------------------------------------------ occupancy ----
class Occupancy:
    """Where someone most likely is, inferred from corridor crossings.

    This deliberately does not try to compute a position. WiFi's 20 MHz gives
    7.5 m of range resolution, so a continuous fix is not available at any price.
    What is available is direction at a chokepoint, which is reliable -- and
    since people move between rooms through chokepoints, chaining those
    crossings gives a room-level estimate that degrades gracefully instead of
    wandering.
    """

    def __init__(self, cfg):
        self.house = cfg.get("house")
        self.rooms = {r["id"]: r for r in (self.house or {}).get("rooms", [])}
        self.where = None
        self.confidence = 0.0
        self.trail = deque(maxlen=10)
        self.last_move = 0.0

    def on_pass(self, ev, connects):
        if not self.rooms or not connects or len(connects) != 2:
            return
        if ev.get("kind") != "pass":
            return
        low, high = connects
        src, dst = (low, high) if ev["direction"] > 0 else (high, low)
        if dst not in self.rooms:
            return

        if self.where is None:
            self.confidence = 0.45              # first sighting, no prior
        elif self.where == src:
            self.confidence = min(1.0, self.confidence + 0.3)   # consistent
        elif self.where == dst:
            self.confidence = 0.3               # already thought they were there
        else:
            self.confidence = 0.25              # our estimate was wrong; reset

        self.where = dst
        self.last_move = ev["t"]
        self.trail.append({"room": dst, "t": ev["t"], "from": src})

    def snapshot(self):
        if not self.house:
            return None
        age = time.time() - self.last_move if self.last_move else None
        # Belief decays: after half an hour with no crossing, they could be
        # anywhere, or gone.
        conf = 0.0 if age is None else max(0.0, self.confidence - age / 1800.0)
        return {
            "house": self.house,
            "where": self.where,
            "confidence": round(conf, 2),
            "age": round(age) if age is not None else None,
            "trail": list(self.trail),
        }


# -------------------------------------------------------------- monitor ----
class Monitor:
    def __init__(self, cfg):
        self.cfg = cfg
        self.doors = [Door(d, cfg) for d in cfg["doors"]]
        # One flat lookup so an arriving packet finds its node without knowing
        # which door it belongs to.
        self.by_id = {n.id: n for d in self.doors for n in d.nodes}
        self.passes = deque(maxlen=80)
        self.occupancy = Occupancy(cfg)
        self.clients = set()

    def ingest(self, payload):
        node = self.by_id.get(payload.get("id"))
        if node:
            node.update(float(payload.get("score", -1)),
                        int(payload.get("pkts", 0)),
                        int(payload.get("rssi", 0)),
                        bool(payload.get("roam", 0)),
                        str(payload.get("ap", "")))

    def tick(self):
        for door in self.doors:
            ev = door.tick()
            if ev:
                self.passes.appendleft(ev)
                self.occupancy.on_pass(ev, door.corridor.get("connects"))

    def reload(self, cfg):
        """Apply an edited config in place. Nodes keep whatever they have
        already learned, so changing a door label or nudging a position by
        10 cm does not cost you a 20-second recalibration."""
        learned = {nid: (n.baseline, n.spread, n.last_seen, n.level)
                   for nid, n in self.by_id.items()}
        cfg["sensitivity"] = self.cfg["sensitivity"]      # slider wins over file
        where, conf = self.occupancy.where, self.occupancy.confidence
        self.cfg = cfg
        self.occupancy = Occupancy(cfg)
        self.occupancy.where, self.occupancy.confidence = where, conf
        self.doors = [Door(d, cfg) for d in cfg["doors"]]
        self.by_id = {n.id: n for d in self.doors for n in d.nodes}
        for nid, node in self.by_id.items():
            if nid in learned and learned[nid][0] is not None:
                node.baseline, node.spread, node.last_seen, node.level = learned[nid]

    def calibrate_all(self):
        for node in self.by_id.values():
            node.start_calibration(self.cfg["calibrate_seconds"])

    def snapshot(self):
        return {
            "t": time.time(),
            "sensitivity": self.cfg["sensitivity"],
            "doors": [d.snapshot() for d in self.doors],
            "occupancy": self.occupancy.snapshot(),
            "passes": [{k: v for k, v in p.items() if k != "track"} for p in self.passes],
        }


def validate(cfg):
    """Raise ValueError with something a human can act on."""
    doors = cfg.get("doors")
    if not isinstance(doors, list) or not doors:
        raise ValueError("need at least one door")
    seen = set()
    for d in doors:
        for key in ("id", "label", "corridor", "nodes"):
            if key not in d:
                raise ValueError(f"door is missing '{key}'")
        cor = d["corridor"]
        length = float(cor["length_m"])
        if length <= 0:
            raise ValueError(f"{d['label']}: corridor length must be positive")
        if not 0 <= float(cor["door_m"]) <= length:
            raise ValueError(f"{d['label']}: door must sit within the corridor")
        if len(cor.get("ends", [])) != 2:
            raise ValueError(f"{d['label']}: needs two end names")
        if len(d["nodes"]) < 2:
            raise ValueError(f"{d['label']}: needs at least two nodes to get direction")
        for n in d["nodes"]:
            if n["id"] in seen:
                raise ValueError(f"node id '{n['id']}' is used twice")
            seen.add(n["id"])
            if not 0 <= float(n["pos_m"]) <= length:
                raise ValueError(f"{n['name']}: position must sit within the corridor")
        positions = sorted(float(n["pos_m"]) for n in d["nodes"])
        if any(b - a < 0.3 for a, b in zip(positions, positions[1:])):
            raise ValueError(f"{d['label']}: nodes closer than 30 cm cannot be timed apart")
        p = cor.get("plan")
        if p and not all(isinstance(p.get(k), (int, float))
                         for k in ("x0", "y0", "x1", "y1")):
            raise ValueError(f"{d['label']}: corridor plan coordinates must be numbers")
        for lm in cor.get("landmarks", []):
            if not 0 <= float(lm["pos_m"]) <= length:
                raise ValueError("a landmark sits outside the corridor")
    house = cfg.get("house")
    if house:
        if not house.get("rooms"):
            raise ValueError("the house needs at least one room")
        ids = set()
        for r in house["rooms"]:
            for key in ("id", "name", "x", "y", "w", "h"):
                if key not in r:
                    raise ValueError(f"a room is missing '{key}'")
            if r["id"] in ids:
                raise ValueError(f"two rooms share the id '{r['id']}'")
            ids.add(r["id"])
            if float(r["w"]) <= 0 or float(r["h"]) <= 0:
                raise ValueError(f"{r['name']}: width and height must be positive")
        for d in doors:
            for room in d["corridor"].get("connects", []):
                if room not in ids:
                    raise ValueError(f"{d['label']} connects to '{room}', "
                                     f"which is not a room")
    return cfg


async def get_config(request):
    return web.json_response(load_config())


async def post_config(request):
    try:
        cfg = validate(await request.json())
    except (ValueError, KeyError, TypeError) as err:
        return web.json_response({"error": str(err)}, status=400)
    CONFIG_PATH.write_text(json.dumps(cfg, indent=2))
    request.app["monitor"].reload(cfg)
    return web.json_response({"ok": True})


class UDPReceiver(asyncio.DatagramProtocol):
    def __init__(self, monitor):
        self.monitor = monitor
        self.transport = None

    def connection_made(self, transport):
        self.transport = transport

    def datagram_received(self, data, addr):
        try:
            msg = json.loads(data.decode("utf-8", "ignore"))
        except ValueError:
            return

        # A node that doesn't know where we are broadcasts a hello. Answering it
        # is the whole discovery protocol -- the reply's source address is the
        # information the node needs, so it can stop broadcasting and unicast
        # from then on.
        if msg.get("hello"):
            self.transport.sendto(b'{"motion-server":1}', addr)
            known = msg.get("id") in self.monitor.by_id
            print(f"hello from {msg.get('id')} at {addr[0]}"
                  f"{'' if known else '  (not in config.json)'}")
            return

        try:
            self.monitor.ingest(msg)
        except (KeyError, TypeError, ValueError):
            pass


# ------------------------------------------------------------------ web ----
async def ws_handler(request):
    mon = request.app["monitor"]
    ws = web.WebSocketResponse(heartbeat=20)
    await ws.prepare(request)
    mon.clients.add(ws)
    try:
        async for msg in ws:
            if msg.type is not WSMsgType.TEXT:
                continue
            try:
                cmd = json.loads(msg.data)
            except ValueError:
                continue
            name = cmd.get("cmd")
            if name == "calibrate":
                mon.calibrate_all()
            elif name == "sensitivity":
                mon.cfg["sensitivity"] = max(2.0, min(20.0, float(cmd.get("value", 6))))
    finally:
        mon.clients.discard(ws)
    return ws


async def ticker(app):
    mon = app["monitor"]
    try:
        while True:
            await asyncio.sleep(FRAME_DT)
            mon.tick()
    except asyncio.CancelledError:
        pass


async def broadcaster(app):
    mon = app["monitor"]
    try:
        while True:
            await asyncio.sleep(0.1)
            if not mon.clients:
                continue
            payload = json.dumps(mon.snapshot())
            for ws in list(mon.clients):
                try:
                    await ws.send_str(payload)
                except (ConnectionResetError, RuntimeError):
                    mon.clients.discard(ws)
    except asyncio.CancelledError:
        pass


async def on_startup(app):
    loop = asyncio.get_running_loop()
    mon = app["monitor"]
    transport, _ = await loop.create_datagram_endpoint(
        lambda: UDPReceiver(mon), local_addr=("0.0.0.0", mon.cfg["udp_port"]))
    app["udp"] = transport
    app["tasks"] = [asyncio.create_task(ticker(app)),
                    asyncio.create_task(broadcaster(app))]
    print(f"listening for nodes on udp/{mon.cfg['udp_port']}")


async def on_cleanup(app):
    for t in app["tasks"]:
        t.cancel()
    app["udp"].close()


def main():
    cfg = load_config()
    app = web.Application()
    app["monitor"] = Monitor(cfg)
    app.router.add_get("/ws", ws_handler)
    app.router.add_get("/api/config", get_config)
    app.router.add_post("/api/config", post_config)
    # no-store: the dashboard changes whenever the file on disk does, and a
    # cached copy looks exactly like "my edit didn't work"
    app.router.add_get("/", lambda r: web.FileResponse(
        HERE / "static" / "index.html",
        headers={"Cache-Control": "no-store, must-revalidate"}))
    app.router.add_static("/static", HERE / "static")
    app.on_startup.append(on_startup)
    app.on_cleanup.append(on_cleanup)
    ip, port = lan_ip(), cfg["http_port"]
    print()
    print(f"  On this computer :  http://localhost:{port}")
    print(f"  On your phone    :  http://{ip}:{port}")
    print(f"  (phone must be on the same WiFi)")
    print()
    web.run_app(app, port=cfg["http_port"], print=None)


if __name__ == "__main__":
    main()
