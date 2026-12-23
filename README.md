# xtreme house 2.5

**English** · [Deutsch](README.de.md)

![xtreme house](brand/logo.png)

Custom firmware for the Shelly 2.5 (ESP8266): two relays or one blind, two inputs, power metering and automatic calibration.
Web interface, updates and backup come from [xtreme-house-core](https://github.com/dr-apple/xtreme-house-core) and look the same on every xtreme house module.

> **Status 0.1.0: under test.** Relays, inputs, protection and calibration were checked on the device with a simulated motor and load. A run with a real blind motor is still pending.

## Features

- **2 relays or 1 blind**, selectable in the web interface and in Home Assistant
- **Automatic calibration**: measures the run times up and down on its own
- **Power, current, voltage and energy** (today and total) per channel
- **2 inputs** as switch, button, multi-press button or blind button. They switch directly in the device, even without Wi-Fi, or only report to Home Assistant
- **Protection** against overload and overheating, both limits adjustable
- Same output types as the 16-channel relay, including pulse (buzzer) and timer
- Position, relay state and energy counter survive restarts and power failures
- MQTT discovery, the room is passed on as the area
- Web interface in German and English, light and dark, optional password
- Settings backup with encrypted credentials

## Installation

**Warning: the serial header of the Shelly 2.5 carries mains voltage while the device is powered from mains. Always disconnect it completely before flashing.**

With a 3.3 V USB serial adapter and GPIO0 pulled to GND:

```bash
esptool --chip esp8266 write_flash --flash_size 2MB --flash_mode dout 0x0 xh25.bin
```

Saved settings are kept. Later updates run through the web interface.

## First start

1. Without Wi-Fi the device opens the open setup network `XH25-Setup` (no password) after 30 s. It switches off as soon as Wi-Fi is connected.
2. Open `http://192.168.4.1` and enter Wi-Fi and MQTT under *Settings → Network*.

**Reset Wi-Fi:** switch the power off and on five times in a row (less than 10 s each). Only the Wi-Fi credentials are deleted.

## Calibrating the blind

*Control → Start calibration*, or the calibration button in Home Assistant. The blind closes fully, opens fully and closes again. The device detects the end positions when the motor switches off, so the motor needs its own limit switches.

Any button press cancels, the previous times are then kept. If the blind runs the wrong way, set *Direction → swapped*.

In blind mode both relays are never on at the same time. When reversing, the device waits half a second.

## Inputs

| Type | 2 relays | Blind |
|---|---|---|
| Switch | every change toggles | moves while switched on |
| Button | toggles on press | moves, the next press stops |
| Multi-press button | single toggles; double, triple and long go to Home Assistant | single moves or stops, double 50 %, triple 10 % step, hold moves until released |
| Blind, 1 button | like multi-press button | one button for both directions |

Input 1 belongs to relay 1 or *open*, input 2 to relay 2 or *close*. With *Controls: Home Assistant only* the input reports all gestures to Home Assistant and switches nothing itself.

The button on the device toggles relay 1, or moves and stops the blind.

## Protection

If a channel exceeds the configured power (default 2000 W) or the device exceeds the temperature (default 80 °C), both relays switch off. After an overload a new command is enough. After overheating everything stays locked until the device is 10 °C below the limit.

**Status LED:** off = fine, fast blinking = no Wi-Fi, slow blinking = no MQTT, steady = protection has switched off.

## Home Assistant

The device appears through MQTT discovery. It behaves like a relay module and an input module in one, so it works with the [xtreme house](https://github.com/dr-apple/xtreme-house-integration) integration.

`<id>` is the ID of the device, so several devices can be used side by side.

| Topic | Content |
|---|---|
| `xh25_<id>/ch01/state`, `…/set` | Relay `ON`/`OFF` (`ch01`, `ch02`) |
| `xh25_<id>/rl01/set` | `OPEN`, `CLOSE`, `STOP` |
| `xh25_<id>/rl01/position`, `…/position/set` | Position 0 to 100 % |
| `xh25_<id>/cal/set`, `…/calstop/set` | Start and cancel calibration |
| `xh25_<id>/meas/state` | Measurements as JSON |
| `xh25_<id>_in/ch01/state` | Input `ON`/`OFF` (only if not coupled) |
| `xh25_<id>_in/ch01/event/<gesture>` | `single`, `double`, `triple`, `long` |
| `xh25_<id>_in/event` | All gestures as JSON |
| `xh25_<id>/availability` | `online` or `offline` |

## HTTP API

| Endpoint | Method | Purpose |
|---|---|---|
| `/api/state` | GET | State, measurements, inputs |
| `/api/relay?ch=1&v=1` | POST | Switch a relay |
| `/api/cover?a=open` | POST | `open`, `close`, `stop` or `pos` with `v=0…100` |
| `/api/calibrate?a=start` | POST | Calibration `start` or `stop` |
| `/api/input?ch=1&v=1` | POST | Simulate an input: `1`, `0`, `x` ends |
| `/api/config`, `/api/network` | GET / POST, POST | Settings, Wi-Fi and MQTT |
| `/api/export`, `/api/import` | POST | Backup |
| `/api/update?md5=…` | POST | Upload firmware, the checksum is optional |
| `/api/reboot`, `/api/factory?ok=ja` | POST | Restart, factory reset |

## Development

- `pio run -e release` builds the firmware for distribution, it never contains credentials.
- `pio run -e local` takes initial values from `src/secrets.h` (template: `src/secrets.h.example`). Do not share this build.
- `pio run -e sim` is for testing only: motor, load and temperature can be simulated through `/api/sim`.
- Check the logic on the computer: `c++ -std=c++17 test/test_logic.cpp -o t && ./t`, likewise `test/test_wifi.cpp`.

## License

Free for private use, commercial use only with permission. See [LICENSE](LICENSE). The logo is excluded.
