# WiFi Motion Sensor

Detects people walking past a door, through a wall, using WiFi signals.

Each ESP32 pings the router about 100 times a second and records the Channel State Information (CSI) of each reply. A person in the signal path changes the CSI. A Python server calibrates the empty-hallway baseline, detects each pass, works out its direction by comparing nodes, and shows it on a live dashboard.

## Files
| File | Purpose |
|---|---|
| `firmware/wifi_motion_node/` | ESP32 node firmware |
| `server/motion_server.py` | Detection server |
| `server/config.json` | Doors, node positions, sensitivity |
| `server/static/index.html` | Dashboard |

## Setup
1. Set `WIFI_SSID`, `WIFI_PASS` and a unique `NODE_ID` in the firmware, then flash each ESP32 (WROOM-32).
2. Run the server:
   ```bash
   pip install aiohttp
   cd server
   python motion_server.py
   ```
3. Open `http://<server-ip>:8080`, calibrate with the hallway empty, then arm.
