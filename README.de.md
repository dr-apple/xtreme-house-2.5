# xtreme house 2.5

[English](README.md) · **Deutsch**

![xtreme house](brand/logo.png)

Eigene Firmware für den Shelly 2.5 (ESP8266): zwei Relais oder ein Rollladen, zwei Eingänge, Leistungsmessung und automatische Einmessung.
Weboberfläche, Update und Sicherung stammen aus [xtreme-house-core](https://github.com/dr-apple/xtreme-house-core) und sehen aus wie bei allen xtreme-house-Modulen.

> **Stand 0.1.13.** Relais, Eingänge, Upload, Neustart und Home Assistant sind am Gerät geprüft, das Schalten auch an 230 V. Leistungsmessung, Schutz und Einmessung sind bisher nur mit simulierter Last und simuliertem Motor geprüft, ein Lauf mit echter Last und echtem Rollladenmotor steht noch aus. Alle Testfälle: [Testmatrix](docs/testmatrix.md).

## Funktionen

- **2 Relais oder 1 Rollladen**, umschaltbar in der Weboberfläche und in Home Assistant
- **Automatische Einmessung**: misst die Laufzeiten nach oben und unten selbst
- **Leistung, Stromstärke und Verbrauch** (heute, Woche, Monat, Jahr und gesamt) je Kanal, dazu die Spannung
- **2 Eingänge** als Schalter, Taster, Taster mehrfach oder Rollladentaster. Schalten direkt im Gerät, auch ohne WLAN, oder melden sich nur bei Home Assistant
- **Zeitschaltuhr** mit 16 Schaltzeiten je Wochentag, läuft im Gerät auch ohne Home Assistant, siehe [unten](#zeitschaltuhr)
- **Ventile** schließen nach einer festen Höchstzeit von selbst (ab 0.1.10), siehe [unten](#ventile)
- **Schutz** gegen Überlast und Übertemperatur, beide Grenzen einstellbar
- Gewerke wie beim 16-Kanal-Relais, dazu Impuls (Summer) und Zeitschalter
- Position, Relaiszustand und Energiezähler überstehen Neustart und Stromausfall
- MQTT-Discovery, Raum wird als Bereich übergeben
- Weboberfläche auf Deutsch und Englisch, hell und dunkel, optional mit Passwort
- Im Netzwerk unter dem Gerätenamen erreichbar, z. B. `http://kueche-licht.local`, ohne Namen unter `http://xh25-<id>.local` (ab 0.1.13)
- Sicherung der Einstellungen, Zugangsdaten verschlüsselt

## Installation

**Achtung: Die serielle Leiste des Shelly 2.5 führt Netzspannung, sobald das Gerät am Netz hängt. Zum Flashen immer vollständig vom Netz trennen.**

Nötig ist ein serieller USB-Adapter mit 3,3 V. Die Buchse hat 1,27 mm Raster, gezählt ab dem Loch neben dem Taster:

| Loch | Shelly | Adapter |
|---|---|---|
| 1 | GND | GND |
| 2 | GPIO0 | GND, nur zum Flashen |
| 3 | RST | bleibt frei |
| 4 | 3,3 V | 3,3 V |
| 5 | RXD | TX |
| 6 | TXD | RX |

GPIO0 vor den 3,3 V mit GND verbinden. Die LED am Taster leuchtet dann. Flashen im Browser mit dem [Webinstaller](https://dr-apple.github.io/xtreme-house-2.5/) (Chrome oder Edge) oder auf der Kommandozeile:

```bash
esptool --chip esp8266 write_flash --flash_size 2MB --flash_mode dout 0x0 xh25.bin
```

Der Chip nimmt pro Einschalten unter Umständen nur eine Verbindung an. Antwortet er nicht mehr, 3,3 V kurz trennen und neu versuchen. Danach GPIO0 von GND lösen und neu einschalten.

Die gespeicherten Einstellungen bleiben erhalten. Spätere Updates laufen über die Weboberfläche oder in Home Assistant mit der Integration [xtreme house](https://github.com/dr-apple/xtreme-house-integration) ab 0.1.46.

## Weboberfläche

Steuerung mit Eingängen und Testknöpfen, darunter Strommessung und Einmessung, hier als Rollladen:

![Steuerung](docs/images/web-steuerung.jpg)

Status und Verbrauch:

![Status](docs/images/web-status.jpg)

Zeitplan:

![Zeitplan](docs/images/web-zeitplan.jpg)

*Einstellungen → Konfiguration*:

![Konfiguration](docs/images/web-konfiguration.jpg)

## Erste Inbetriebnahme

1. Ohne WLAN öffnet das Gerät nach 30 s das offene Setup-Netz `XH25-Setup` (ohne Passwort). Es schaltet sich ab, sobald ein WLAN verbunden ist.
2. `http://192.168.4.1` öffnen und unter *Einstellungen → Netzwerk* WLAN und MQTT eintragen. *WLAN suchen* zeigt die Netze in der Nähe, antippen übernimmt den Namen (ab 0.1.6).

**WLAN zurücksetzen:** Fünfmal kurz hintereinander den Strom aus- und einschalten (jeweils unter 10 s). Nur die WLAN-Daten werden gelöscht.

**Update-Prüfung vor 0.1.6:** GitHub hat am 26.12.2026 das Zertifikat gewechselt. Ältere Versionen melden beim Prüfen seitdem `http -1`. Dann einmal die neue Firmware-Datei unter *Einstellungen → Firmware* hochladen oder das Update in Home Assistant installieren.

**WLAN nicht wiedergefunden:** Findet das Modul 10 Minuten lang nicht ins WLAN zurück, startet es von selbst neu, aber nur solange kein Ausgang eingeschaltet ist. Ist jemand mit dem Setup-Netz verbunden, wartet es (ab 0.1.11). Uhrzeit und Zeitplan laufen über den Neustart weiter (ab 0.1.12). In 0.1.11 stand der Zeitplan danach still, bis wieder WLAN da war.

**Neustart bei der Update-Prüfung vor 0.1.11:** Mehrere gleichzeitige Zugriffe auf die Weboberfläche während der Prüfung konnten das Modul neu starten. Ab 0.1.11 behoben.

## Rollladen einmessen

*Steuerung → Einmessen starten* oder der Knopf *Einmessen starten* in Home Assistant. Der Rollladen fährt ganz zu, ganz auf und wieder ganz zu. Das Gerät erkennt die Endlagen daran, dass der Motor abschaltet. Dafür braucht der Motor eigene Endschalter.

Jeder Tastendruck bricht ab, die bisherigen Zeiten bleiben dann erhalten. Fährt der Rollladen verkehrt herum, hilft *Drehrichtung → vertauscht*.

Beide Relais sind im Rollladenbetrieb nie gleichzeitig an. Beim Richtungswechsel wartet das Gerät eine halbe Sekunde.

## Eingänge

**Als Rollladen** ist die Belegung ab 0.1.7 vorgegeben: Eingang 1 ist *Öffnen*, Eingang 2 ist *Schließen*. Sind die Taster andersherum angeschlossen, *Belegung → vertauscht* wählen, in Home Assistant *Taster tauschen*. Die Drehrichtung des Motors bleibt davon unberührt.

![Taster im Rollladenbetrieb](docs/images/web-taster.jpg)

*Bedienung* (ab 0.1.8, in Home Assistant *Taster Bedienung*):

| Bedienung | Tippen | Halten |
|---|---|---|
| Tippen und halten (Vorgabe) | fährt ganz, der nächste Druck stoppt | fährt bis zum Loslassen |
| Nur tippen | fährt ganz, der nächste Druck stoppt | wie tippen |
| Nur halten | fährt nur, solange gedrückt ist | fährt bis zum Loslassen |
| Tippen und halten, doppelt an HA (ab 0.1.14) | fährt ganz, der nächste Druck stoppt | fährt bis zum Loslassen |

Bei den ersten beiden fährt doppelt auf 50 % und dreifach ändert um 10 %. Mit *doppelt an HA* fahren diese Gesten nicht, sie kommen als Ereignis in Home Assistant an und sind frei für eigene Automationen, z. B. für ein Licht. Tippen und halten funktionieren weiter ohne Home Assistant. *Nur halten* kennt keine Gesten.

**Bei 2 Relais** ist die Art je Eingang wählbar:

| Art | Verhalten |
|---|---|
| Schalter | jede Änderung schaltet um |
| Taster | schaltet beim Drücken um |
| Taster mehrfach | einzeln schaltet um; doppelt, dreifach und lang gehen an Home Assistant |
| Rollladen 1 Taster | wie Taster mehrfach |

Eingang 1 gehört zu Relais 1, Eingang 2 zu Relais 2. Mit *Schaltet: nur Home Assistant* meldet der Eingang alle Gesten an Home Assistant und schaltet nichts selbst.

Der Taster am Gerät schaltet Relais 1 bzw. fährt und stoppt den Rollladen.

## Zeitschaltuhr

Ab 0.1.9 gibt es den Reiter *Zeitplan* mit bis zu 16 Schaltzeiten. Jede hat eine Uhrzeit, Wochentage und eine Aktion: Relais an oder aus, Rollladen auf, zu oder auf eine Position. Einzelne Zeiten oder die ganze Zeitschaltuhr lassen sich pausieren.

- Der Plan liegt im Gerät und läuft auch ohne Home Assistant, MQTT und WLAN. Sommer- und Winterzeit stellt es selbst um
- Die Uhrzeit kommt aus dem Netz. Nach einem Stromausfall schaltet der Plan erst wieder, wenn das Gerät sie einmal geholt hat. Verpasstes holt es nicht nach
- Zeiten, die nicht zur Betriebsart passen, bleiben gespeichert und werden übersprungen
- Während der Einmessung und nach einer Schutzabschaltung schaltet der Plan nichts ein
- In Home Assistant: Schalter *Zeitschaltuhr* und Sensor *Nächste Schaltung*. Bearbeiten lässt sich der Plan dort mit der Integration ab 0.1.53: Gerät öffnen → *Besuchen*

## Ventile

Ab 0.1.10. Ein Relais mit dem Gewerk *Ventil* schließt spätestens nach der eingestellten Zeit, 1 bis 1440 Minuten, voreingestellt sind 30. Den Wert änderst du in der Konfiguration oder in Home Assistant (*Maximale Öffnungszeit*).

![Ventil](docs/images/web-ventil.jpg)

- Die Abschaltung läuft im Gerät und braucht weder WLAN noch MQTT, Home Assistant oder die Uhrzeit
- Die Zeit zählt ab dem Öffnen, egal ob über Taster, Zeitplan oder Home Assistant. Ein weiterer Befehl zum Öffnen verlängert sie nicht
- Nach einem Neustart oder Stromausfall bleibt das Ventil zu, auch mit *Einschaltverhalten → An* oder *Letzter Zustand*

**Achtung beim Update:** Vorhandene Ventile schließen ab 0.1.10 nach 30 Minuten. Soll ein Relais unbegrenzt an bleiben, wähle das Gewerk *Frei*.

Gegen ein klemmendes Relais oder Ventil hilft die Abschaltung nicht. Nimm für Wasser ein stromlos geschlossenes Ventil und zusätzlich einen Wassersensor.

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
| `xh25_<id>/meas/state` | Messwerte als JSON, siehe unten |
| `xh25_<id>/swap/set`, `…/swap_in/set` | Drehrichtung bzw. Taster tauschen, `ON`/`OFF` |
| `xh25_<id>/cover_keys/set` | `Tippen und halten`, `Nur tippen`, `Nur halten`, `Tippen und halten, doppelt an HA` |
| `xh25_<id>/plan/state`, `…/plan/set` | Zeitplan als JSON, siehe `week_plan.h` in xtreme-house-core |
| `xh25_<id>/plan_on/set` | Zeitschaltuhr `ON`/`OFF` |
| `xh25_<id>/plan_next/state` | Nächste Schaltung als Text |
| `xh25_<id>_in/ch01/state` | Eingang `ON`/`OFF` (gekoppelt nur bei 2 Relais mit „Taster mehrfach“) |
| `xh25_<id>_in/ch01/event/<geste>` | `single`, `double`, `triple`, `long` |
| `xh25_<id>_in/event` | alle Gesten als JSON |
| `xh25_<id>/availability` | `online` oder `offline` |

Die Aufteilung in Home Assistant folgt der Betriebsart:

- **Rollladen:** ein Gerät mit Rollladen, beiden Eingängen, Verbrauch und Einstellungen.
- **2 Relais:** zwei Geräte, jeweils Relais, zugehöriger Eingang und Verbrauch. Beim ersten stehen auch die Angaben zum ganzen Modul wie Firmware, WLAN und Betriebsart.

Die Entitäts-IDs bleiben beim Wechsel erhalten. Für die Zuordnung von Tastern ist die Integration ab 0.1.46 nötig.

Ohne eigenen Namen heißen die Geräte „Relais 1“ und „Relais 2“ bzw. „Rollladen“. Name und Raum stehen unter *Einstellungen → Konfiguration*. Den Raum übernimmt Home Assistant nur beim ersten Anlegen, später dort am Gerät ändern.

### Messwerte

`meas/state` kommt alle 30 s und sofort bei deutlicher Leistungsänderung. `1` und `2` am Ende stehen für den Kanal, `s` für beide zusammen:

| Schlüssel | Inhalt |
|---|---|
| `p1`, `p2`, `ps` | Leistung in W |
| `a1`, `a2`, `as` | Stromstärke in A (`as` ist der größere der beiden Werte) |
| `d1`, `d2`, `ds` | Verbrauch heute in kWh |
| `w1`, `w2`, `ws` | Verbrauch in dieser Woche, ab Montag |
| `m1`, `m2`, `ms` | Verbrauch in diesem Monat |
| `y1`, `y2`, `ys` | Verbrauch in diesem Jahr |
| `e1`, `e2`, `es` | Verbrauch gesamt |
| `v`, `t`, `rssi` | Spannung in V, Temperatur in °C, WLAN-Signal in dBm |

Der Zeitraum wechselt um Mitternacht. Dafür braucht das Gerät die Uhrzeit vom Router oder aus dem Internet. Die Zählerstände werden alle 10 Minuten gespeichert, ein Stromausfall kostet also höchstens den Verbrauch dieser Zeit.

## HTTP-API

| Endpunkt | Methode | Zweck |
|---|---|---|
| `/api/state` | GET | Zustand, Messwerte, Eingänge |
| `/api/relay?ch=1&v=1` | POST | Relais schalten |
| `/api/cover?a=open` | POST | `open`, `close`, `stop` oder `pos` mit `v=0…100` |
| `/api/calibrate?a=start` | POST | Einmessung `start` oder `stop` |
| `/api/input?ch=1&v=1` | POST | Eingang simulieren: `1`, `0`, `x` beendet |
| `/api/plan` | GET / POST | Zeitplan |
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
