# SENG3030 IoT Project Prototype

An IoT alerting prototype built for SENG3030. Each M5StickC Plus device
publishes its sensor readings and microphone clips to an MQTT broker, and a
desktop Control Panel tells each device which MQTT topics to subscribe to for
display and audio playback.

Team: happy7470 (Happy Tyagi), dattu1022 (Donald Attu)

## Repository layout

| Folder | Contents |
|---|---|
| `firmware/` | PlatformIO project for the M5StickC Plus device |
| `control_panel/` | Python / Tkinter Control Panel |

## Control Panel setup

1. Install Python 3 and the dependencies:

   ```
   pip install -r control_panel/requirements.txt
   ```

2. Create your configuration from the template and fill in your MQTT password:

   ```
   cd control_panel
   copy config.example.json config.json
   ```

   `config.json` is gitignored so the password is never committed. It also
   holds the broker, your username, section day, device list and the default
   topics shown in the panel.

3. Run the panel (from the `control_panel` folder):

   ```
   python control_panel.py
   ```

The panel listens to `SENG3030/#` and lists every topic it sees. Pick a
device and a topic, then press **Subscribe** or **Unsubscribe**, or press
**Send defaults** to subscribe the device to every topic in `default_topics`.

## MQTT topics

| Purpose | Topic | Payload |
|---|---|---|
| Sensor data | `SENG3030/<Day>/<user>/sht30/...` | Value, sent every 1 s |
| Mic meta | `SENG3030/<Day>/<user>/mic/meta` | `numbytes: nnnn` |
| Mic audio | `SENG3030/<Day>/<user>/mic/bytes` | Raw 8 kHz 16-bit mono bytes |
| Subscribe | `SENG3030/<Day>/<controller>/<device>/subscribe` | A topic filter |
| Unsubscribe | `SENG3030/<Day>/<controller>/<device>/unsubscribe` | A topic filter |

For example, publishing `SENG3030/Friday/dattu1022/mic/#` on
`SENG3030/Friday/happy7470/happy7470/subscribe` subscribes device
`happy7470` to both of `dattu1022`'s mic topics.
