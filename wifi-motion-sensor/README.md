# WiFi Motion Sensor

Detects people walking past a door, through a wall, using the WiFi signal that's already in the house. No cameras or motion sensors.

## How it works
Each ESP32 node pings the WiFi router about 100 times a second and records the Channel State Information (CSI) of every reply. When a person walks through the signal path, the CSI changes. The nodes stream this to a Python server, which:
- learns the "empty hallway" noise floor during calibration
- detects when a node's signal jumps above it
- cross-correlates the nodes along a corridor to work out **which direction** someone walked
- shows it all live on a web dashboard, with alerts

Multiple doors can feed one dashboard.

## Files
| File | What it does |
|---|---|
| `firmware/wifi_motion_node/wifi_motion_node.ino` | ESP32 node firmware (flash to every board, unique `NODE_ID` each) |
| `server/motion_server.py` | Python server that processes CSI and detects passes |
| `server/config.json` | Doors, corridor measurements, node positions, sensitivity |
| `server/static/index.html` | Live dashboard |

## Setup
1. In the firmware, set `WIFI_SSID`, `WIFI_PASS`, and a unique `NODE_ID`, then flash each classic ESP32 (WROOM-32; not ESP8266 or C6).
2. Run the server:
   ```bash
   pip install aiohttp
   cd server
   python motion_server.py
   ```
3. Open `http://<server-ip>:8080` on any phone or computer, calibrate with the hallway empty, then arm.
