# xtreme house 2.5

[English](README.md) · **Deutsch**

![xtreme house](brand/logo.png)

Eigene Firmware für den Shelly 2.5 (ESP8266): zwei Relais oder ein Rollladen, zwei Eingänge, Leistungsmessung und automatische Einmessung.
Weboberfläche, Update und Sicherung stammen aus [xtreme-house-core](https://github.com/dr-apple/xtreme-house-core) und sehen aus wie bei allen xtreme-house-Modulen.

> **Stand 0.1.0: in Erprobung.** Relais, Eingänge, Schutz und Einmessung sind am Gerät geprüft, Motor und Last dabei simuliert. Eine Messung mit echtem Rollladenmotor steht noch aus.

## Funktionen

- **2 Relais oder 1 Rollladen**, umschaltbar in der Weboberfläche und in Home Assistant
- **Automatische Einmessung**: misst die Laufzeiten nach oben und unten selbst
- **Leistung, Strom, Spannung und Energie** (heute und gesamt), je Kanal
- **2 Eingänge** als Schalter, Taster, Taster mehrfach oder Rollladentaster. Schalten direkt im Gerät, auch ohne WLAN, oder melden sich nur bei Home Assistant
- **Schutz** gegen Überlast und Übertemperatur, beide Grenzen einstellbar
- Gewerke wie beim 16-Kanal-Relais, dazu Impuls (Summer) und Zeitschalter
- Position, Relaiszustand und Energiezähler überstehen Neustart und Stromausfall
- MQTT-Discovery, Raum wird als Bereich übergeben
- Weboberfläche auf Deutsch und Englisch, hell und dunkel, optional mit Passwort
- Sicherung der Einstellungen, Zugangsdaten verschlüsselt

## Installation

**Achtung: Die serielle Leiste des Shelly 2.5 führt Netzspannung, sobald das Gerät am Netz hängt. Zum Flashen immer vollständig vom Netz trennen.**

Mit einem seriellen USB-Adapter (3,3 V) und GPIO0 auf GND:

```bash
esptool --chip esp8266 write_flash --flash_size 2MB --flash_mode dout 0x0 xh25.bin
```

Die gespeicherten Einstellungen bleiben dabei erhalten. Spätere Updates laufen über die Weboberfläche.

## Erste Inbetriebnahme

1. Ohne WLAN öffnet das Gerät nach 30 s das offene Setup-Netz `XH25-Setup` (ohne Passwort). Es schaltet sich ab, sobald ein WLAN verbunden ist.
2. `http://192.168.4.1` öffnen und unter *Einstellungen → Netzwerk* WLAN und MQTT eintragen.

**WLAN zurücksetzen:** Fünfmal kurz hintereinander den Strom aus- und einschalten (jeweils unter 10 s). Nur die WLAN-Daten werden gelöscht.

## Rollladen einmessen

*Steuerung → Einmessen starten* oder der Knopf *Rollladen einmessen* in Home Assistant. Der Rollladen fährt ganz zu, ganz auf und wieder ganz zu. Das Gerät erkennt die Endlagen daran, dass der Motor abschaltet. Dafür braucht der Motor eigene Endschalter.

Jeder Tastendruck bricht ab, die bisherigen Zeiten bleiben dann erhalten. Fährt der Rollladen verkehrt herum, hilft *Drehrichtung → vertauscht*.

Beide Relais sind im Rollladenbetrieb nie gleichzeitig an. Beim Richtungswechsel wartet das Gerät eine halbe Sekunde.

## Eingänge

| Art | 2 Relais | Rollladen |
|---|---|---|
| Schalter | jede Änderung schaltet um | fährt, solange er eingeschaltet ist |
| Taster | schaltet beim Drücken um | fährt, der nächste Druck stoppt |
| Taster mehrfach | einzeln schaltet um; doppelt, dreifach und lang gehen an Home Assistant | einzeln fährt oder stoppt, doppelt 50 %, dreifach 10-%-Schritt, halten fährt bis zum Loslassen |
| Rollladen 1 Taster | wie Taster mehrfach | ein Taster für beide Richtungen |

Eingang 1 gehört zu Relais 1 bzw. *Auf*, Eingang 2 zu Relais 2 bzw. *Zu*. Mit *Schaltet: nur Home Assistant* meldet der Eingang alle Gesten an Home Assistant und schaltet nichts selbst.

Der Taster am Gerät schaltet Relais 1 bzw. fährt und stoppt den Rollladen.

## Schutz

Überschreitet ein Kanal die eingestellte Leistung (Standard 2000 W) oder das Gerät die Temperatur (Standard 80 °C), gehen beide Relais aus. Nach Überlast genügt ein neuer Einschaltbefehl. Nach Übertemperatur bleibt alles gesperrt, bis das Gerät 10 °C unter der Grenze liegt.

**Status-LED:** aus = alles in Ordnung, schnelles Blinken = kein WLAN, langsames Blinken = kein MQTT, dauerhaft an = Schutz hat abgeschaltet.

## Home Assistant

Das Gerät erscheint über MQTT-Discovery. Es verhält sich wie ein Relais- und ein Eingangsmodul in einem, deshalb funktioniert es mit der Integration [xtreme house](https://github.com/dr-apple/xtreme-house-integration).

`<id>` ist die Kennung des Geräts, dadurch sind mehrere Geräte nebeneinander möglich.

| Topic | Inhalt |
|---|---|
| `xh25_<id>/ch01/state`, `…/set` | Relais `ON`/`OFF` (`ch01`, `ch02`) |
| `xh25_<id>/rl01/set` | `OPEN`, `CLOSE`, `STOP` |
| `xh25_<id>/rl01/position`, `…/position/set` | Position 0 bis 100 % |
| `xh25_<id>/cal/set`, `…/calstop/set` | Einmessung starten und abbrechen |
| `xh25_<id>/meas/state` | Messwerte als JSON |
| `xh25_<id>_in/ch01/state` | Eingang `ON`/`OFF` (nur wenn nicht gekoppelt) |
| `xh25_<id>_in/ch01/event/<geste>` | `single`, `double`, `triple`, `long` |
| `xh25_<id>_in/event` | alle Gesten als JSON |
| `xh25_<id>/availability` | `online` oder `offline` |

## HTTP-API

| Endpunkt | Methode | Zweck |
|---|---|---|
| `/api/state` | GET | Zustand, Messwerte, Eingänge |
| `/api/relay?ch=1&v=1` | POST | Relais schalten |
| `/api/cover?a=open` | POST | `open`, `close`, `stop` oder `pos` mit `v=0…100` |
| `/api/calibrate?a=start` | POST | Einmessung `start` oder `stop` |
| `/api/input?ch=1&v=1` | POST | Eingang simulieren: `1`, `0`, `x` beendet |
| `/api/config`, `/api/network` | GET / POST, POST | Einstellungen, WLAN und MQTT |
| `/api/export`, `/api/import` | POST | Sicherung |
| `/api/update?md5=…` | POST | Firmware hochladen, die Prüfsumme ist optional |
| `/api/reboot`, `/api/factory?ok=ja` | POST | Neustart, Werkseinstellungen |

## Entwicklung

- `pio run -e release` baut die Firmware zum Verteilen, sie enthält nie Zugangsdaten.
- `pio run -e local` übernimmt Startwerte aus `src/secrets.h` (Vorlage: `src/secrets.h.example`). Diesen Bau nicht weitergeben.
- `pio run -e sim` ist nur zum Testen: Motor, Last und Temperatur lassen sich über `/api/sim` simulieren.
- Logik am Rechner prüfen: `c++ -std=c++17 test/test_logic.cpp -o t && ./t`, ebenso `test/test_wifi.cpp`.

## Lizenz

Privat frei nutzbar, kommerzielle Nutzung nur mit Zustimmung. Siehe [LICENSE](LICENSE). Das Logo ist davon ausgenommen.
