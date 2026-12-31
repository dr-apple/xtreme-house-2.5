# xtreme house 2.5

**English** · [Deutsch](README.de.md)

![xtreme house](brand/logo.png)

Custom firmware for the Shelly 2.5 (ESP8266): two relays or one blind, two inputs, power metering and automatic calibration.
Web interface, updates and backup come from [xtreme-house-core](https://github.com/dr-apple/xtreme-house-core) and look the same on every xtreme house module.

> **Status 0.1.13.** Relays, inputs, uploads, restart and Home Assistant were checked on the device, switching also on 230 V. Metering, protection and calibration were only checked with a simulated load and motor so far, a run with a real load and a real blind motor is still pending. All test cases: [test matrix](docs/testmatrix.md) (German).

## Features

- **2 relays or 1 blind**, selectable in the web interface and in Home Assistant
- **Automatic calibration**: measures the run times up and down on its own
- **Power, current and consumption** (today, week, month, year and total) per channel, plus voltage
- **2 inputs** as switch, button, multi-press button or blind button. They switch directly in the device, even without Wi-Fi, or only report to Home Assistant
- **Timer** with 16 switching times per weekday, runs in the device even without Home Assistant, see [below](#timer)
- **Valves** close by themselves after a fixed maximum time (from 0.1.10), see [below](#valves)
- **Protection** against overload and overheating, both limits adjustable
- Same output types as the 16-channel relay, including pulse (buzzer) and timer
- Position, relay state and energy counter survive restarts and power failures
- MQTT discovery, the room is passed on as the area
- Web interface in German and English, light and dark, optional password
- Reachable in the network by its device name, e.g. `http://kitchen-light.local`, without a name at `http://xh25-<id>.local` (from 0.1.13)
- Settings backup with encrypted credentials

## Installation

**Warning: the serial header of the Shelly 2.5 carries mains voltage while the device is powered from mains. Always disconnect it completely before flashing.**

You need a 3.3 V USB serial adapter. The header has 1.27 mm spacing, counted from the hole next to the button:

| Hole | Shelly | Adapter |
|---|---|---|
| 1 | GND | GND |
| 2 | GPIO0 | GND, only while flashing |
| 3 | RST | not connected |
| 4 | 3.3 V | 3.3 V |
| 5 | RXD | TX |
| 6 | TXD | RX |

Connect GPIO0 to GND before 3.3 V. The LED next to the button then lights up. Flash in the browser with the [web installer](https://dr-apple.github.io/xtreme-house-2.5/) (Chrome or Edge), or on the command line:

```bash
esptool --chip esp8266 write_flash --flash_size 2MB --flash_mode dout 0x0 xh25.bin
```

The chip may accept only one connection per power-up. If it stops answering, disconnect 3.3 V briefly and try again. Afterwards disconnect GPIO0 from GND and power it up again.

Saved settings are kept. Later updates run through the web interface, or through Home Assistant with the [xtreme house](https://github.com/dr-apple/xtreme-house-integration) integration from 0.1.46.

## Web interface

Control with inputs and test buttons, power metering and calibration below, here as a blind:

![Control](docs/images/web-steuerung.jpg)

Status and consumption:

![Status](docs/images/web-status.jpg)

Schedule:

![Schedule](docs/images/web-zeitplan.jpg)

*Settings → Configuration*:

![Configuration](docs/images/web-konfiguration.jpg)

## First start

1. Without Wi-Fi the device opens the open setup network `XH25-Setup` (no password) after 30 s. It switches off as soon as Wi-Fi is connected.
2. Open `http://192.168.4.1` and enter Wi-Fi and MQTT under *Settings → Network*. *Search Wi-Fi* lists the networks nearby, tap one to take over its name (from 0.1.6).

**Reset Wi-Fi:** switch the power off and on five times in a row (less than 10 s each). Only the Wi-Fi credentials are deleted.

**Update check before 0.1.6:** GitHub changed its certificate on 26 December 2026. Older versions report `http -1` since then. Upload the new firmware file once under *Settings → Firmware*, or install the update in Home Assistant.

**Wi-Fi not found again:** if the module has not found its way back to the Wi-Fi for 10 minutes, it restarts by itself, but only while no output is on. It waits while someone is connected to the setup network (from 0.1.11). Time and schedule keep running across the restart (from 0.1.12). In 0.1.11 the schedule stopped after it until the Wi-Fi was back.

**Restart during the update check before 0.1.11:** several simultaneous requests to the web interface during the check could restart the module. Fixed from 0.1.11.

## Calibrating the blind

*Control → Start calibration*, or the calibration button in Home Assistant. The blind closes fully, opens fully and closes again. The device detects the end positions when the motor switches off, so the motor needs its own limit switches.

Any button press cancels, the previous times are then kept. If the blind runs the wrong way, set *Direction → swapped*.

In blind mode both relays are never on at the same time. When reversing, the device waits half a second.

## Inputs

**As a blind** the assignment is fixed from 0.1.7: input 1 is *open*, input 2 is *close*. If the buttons are wired the other way round, set *Assignment → swapped*, or *Taster tauschen* in Home Assistant. This does not change the motor direction.

![Buttons in blind mode](docs/images/web-taster.jpg)

*Operation* (from 0.1.8, *Taster Bedienung* in Home Assistant):

| Operation | Tap | Hold |
|---|---|---|
| Tap and hold (default) | moves fully, the next press stops | moves until released |
| Tap only | moves fully, the next press stops | same as tap |
| Hold only | moves only while pressed | moves until released |
| Tap and hold, double to HA (from 0.1.14) | moves fully, the next press stops | moves until released |

With the first two, double moves to 50 % and triple changes by 10 %. With *double to HA* these gestures do not move the blind, they arrive as events in Home Assistant and are free for your own automations, e.g. for a light. Tap and hold keep working without Home Assistant. *Hold only* has no gestures.

**With 2 relays** the type can be chosen for each input:

| Type | Behaviour |
|---|---|
| Switch | every change toggles |
| Button | toggles on press |
| Multi-press button | single toggles; double, triple and long go to Home Assistant |
| Blind, 1 button | like multi-press button |

Input 1 belongs to relay 1, input 2 to relay 2. With *Controls: Home Assistant only* the input reports all gestures to Home Assistant and switches nothing itself.

The button on the device toggles relay 1, or moves and stops the blind.

## Timer

From 0.1.9 the *Schedule* tab holds up to 16 switching times. Each has a time, weekdays and an action: relay on or off, blind open, close or to a position. Single times or the whole timer can be paused.

- The plan is stored in the device and runs without Home Assistant, MQTT and Wi-Fi. Daylight saving time is handled automatically
- The time comes from the network. After a power failure the plan only switches again once the device has fetched it. Missed times are not caught up
- Times that do not fit the operating mode stay stored and are skipped
- During calibration and after a protective shutdown the plan switches nothing on
- In Home Assistant: switch *Zeitschaltuhr* and sensor *Nächste Schaltung* (next switching). Editing the plan there needs the integration from 0.1.53: open the device → *Visit*

## Valves

From 0.1.10. A relay of type *Valve* closes at the latest after the configured time, 1 to 1440 minutes, 30 by default. Change the value in the configuration or in Home Assistant (*Maximale Öffnungszeit*).

![Valve](docs/images/web-ventil.jpg)

- The cut-off runs in the device and needs no Wi-Fi, MQTT, Home Assistant or clock time
- The time counts from opening, whether by button, schedule or Home Assistant. Another open command does not extend it
- After a restart or a power failure the valve stays closed, even with *Power-on behaviour → On* or *Last state*

**Note when updating:** existing valves close after 30 minutes from 0.1.10 on. If a relay has to stay on without a limit, use the type *Free*.

The cut-off does not help against a stuck relay or valve. For water, use a normally closed valve and a water sensor as well.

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
| `xh25_<id>/meas/state` | Measurements as JSON, see below |
| `xh25_<id>/swap/set`, `…/swap_in/set` | Swap motor direction or buttons, `ON`/`OFF` |
| `xh25_<id>/cover_keys/set` | `Tippen und halten` (tap and hold), `Nur tippen` (tap only), `Nur halten` (hold only), `Tippen und halten, doppelt an HA` (tap and hold, double to HA) |
| `xh25_<id>/plan/state`, `…/plan/set` | Schedule as JSON, see `week_plan.h` in xtreme-house-core |
| `xh25_<id>/plan_on/set` | Timer `ON`/`OFF` |
| `xh25_<id>/plan_next/state` | Next switching as text (German) |
| `xh25_<id>_in/ch01/state` | Input `ON`/`OFF` (when coupled only with 2 relays and "Taster mehrfach") |
| `xh25_<id>_in/ch01/event/<gesture>` | `single`, `double`, `triple`, `long` |
| `xh25_<id>_in/event` | All gestures as JSON |
| `xh25_<id>/availability` | `online` or `offline` |

The devices in Home Assistant follow the operating mode:

- **Blind:** one device with the blind, both inputs, consumption and settings.
- **2 relays:** two devices, each with a relay, its input and consumption. The first one also holds everything about the whole module such as firmware, Wi-Fi and operating mode.

Entity IDs are kept when switching. Assigning buttons needs the integration from 0.1.46.

Without names of their own the devices are called "Relais 1" and "Relais 2", or "Rollladen". Set the name and room under *Settings → Configuration*. Home Assistant only takes over the room when it first creates the device, change it there afterwards.

### Measurements

`meas/state` is sent every 30 s and immediately when the power changes noticeably. A trailing `1` or `2` is the channel, `s` is both together:

| Key | Content |
|---|---|
| `p1`, `p2`, `ps` | Power in W |
| `a1`, `a2`, `as` | Current in A (`as` is the larger of the two) |
| `d1`, `d2`, `ds` | Consumption today in kWh |
| `w1`, `w2`, `ws` | Consumption this week, starting Monday |
| `m1`, `m2`, `ms` | Consumption this month |
| `y1`, `y2`, `ys` | Consumption this year |
| `e1`, `e2`, `es` | Total consumption |
| `v`, `t`, `rssi` | Voltage in V, temperature in °C, Wi-Fi signal in dBm |

Periods change at midnight. The device needs the time from the router or the internet for this. Counters are saved every 10 minutes, so a power failure costs at most the consumption of that time.

## HTTP API

| Endpoint | Method | Purpose |
|---|---|---|
| `/api/state` | GET | State, measurements, inputs |
| `/api/relay?ch=1&v=1` | POST | Switch a relay |
| `/api/cover?a=open` | POST | `open`, `close`, `stop` or `pos` with `v=0…100` |
| `/api/calibrate?a=start` | POST | Calibration `start` or `stop` |
| `/api/input?ch=1&v=1` | POST | Simulate an input: `1`, `0`, `x` ends |
| `/api/plan` | GET / POST | Schedule |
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
