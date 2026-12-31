# Testmatrix xtreme house 2.5

190 Testfälle: Relais, Rollladen, Eingänge, Schutz, System, Home Assistant und Zeitschaltuhr.

**Stand 31.12.2026:** Alle 158 simulierbaren Fälle bestanden. 47 Fälle sind auch mit echten Tasten geprüft, 8 folgen noch, dazu 10 Fälle, die sich nur am Gerät prüfen lassen. 7 Fälle brauchen beide Tasten gleichzeitig (Eintrag „verriegelt“). Der angeschlossene Doppeltaster ist mechanisch verriegelt, diese Fälle bleiben deshalb bei der Simulation.

- Getestet am Shelly 2.5 an 230 V ohne angeschlossene Last, mit Integration 0.1.44 und Home Assistant 2026.12. F01 bis F10 und F15 auch mit 0.1.45
- Tastendrücke kamen über die Testeingabe der Firmware (`/api/input`). Sie durchlaufen dieselbe Entprellung und Gestenerkennung wie echte Tasten
- Teil D lief mit dem Testbau `sim`: Last, Motor und Temperatur sind dort simuliert
- D25 bis D28 sind mit 0.1.4 geprüft, D20 bis D24 mit 0.1.3, der Kalender zusätzlich am Rechner für alle Tage von 2024 bis 2099.
- Teil H (Zeitschaltuhr) ist am 26.12.2026 mit 0.1.9 geprüft
- Teil I (Ventile) ist am 26.12.2026 mit 0.1.10 geprüft
- C66 ist am 31.12.2026 mit 0.1.14 an einem verbauten Rollladen geprüft, dreifach nur über die Testeingabe. C33, C34, C42 bis C44, C56, C61, C62 und C65 sind am 30.12.2026 mit 0.1.13 auch mit echten Tasten geprüft
- C61 bis C65 sind am 26.12.2026 mit 0.1.8 geprüft, C56 bis C60 mit 0.1.7
- C55 ist mit 0.1.2 geprüft. C35, C54 und die Uploads (E14 bis E17) sind mit der veröffentlichten 0.1.1 geprüft, D, E03 bis E13 und F01 bis F11 mit dem Testbau von 0.1.1, A, B, E01, E02 und die übrigen Eingangstests mit 0.1.0

| Geste | Erkennung |
|---|---|
| doppel, dreifach | Pause zwischen den Klicks unter 0,4 s |
| lang | ab 0,8 s, einstellbar |
| kombi | beide Taster innerhalb von 0,3 s |

## A. Betrieb mit 2 Relais

| Nr | Test | Erwartet | Simuliert |
|---|---|---|---|
| A01 | Betriebsart „2 Relais“ aus Home Assistant | Umgestellt, beide Relais aus | OK |
| A02 | Relais 1 ein und aus | Schaltet, Rückmeldung kommt | OK |
| A03 | Relais 2 ein und aus | Schaltet, Rückmeldung kommt | OK |
| A04 | Beide Relais ein | Beide an | OK |
| A05 | Relais 1 aus, Relais 2 läuft | Nur Relais 1 geht aus | OK |
| A06 | Beide über die Weboberfläche | Schalten ein und aus | OK |
| A07 | Ungültige Aufrufe über das Web | Abgelehnt, nichts schaltet | OK |
| A08 | Ungültige MQTT-Befehle | Nichts schaltet | OK |
| A09 | 20 Befehle in 2 s | Endzustand und Meldung stimmen | OK |
| A10 | Gewerk Summer, 1,5 s | Fällt nach der Zeit ab | OK |
| A11 | Zeitschalter, 3 s | Fällt nach der Zeit ab | OK |
| A12 | Summer vorzeitig aus | Sofort aus | OK |
| A13 | Zeitschalter erneut ein | Zeit beginnt neu | OK |
| A14 | Laufzeit aus Home Assistant geändert | Neue Zeit gilt | OK |
| A15 | Laufzeit zu klein (5 ms) | Wird auf 100 ms begrenzt | OK |
| A16 | 14 Gewerke nacheinander | Je genau eine passende Entität, alle schalten | OK |
| A17 | Kanal auf „Aus“ | Lässt sich nicht schalten | OK |
| A18 | Einschaltverhalten Aus, Neustart | Beide aus | OK |
| A19 | Einschaltverhalten Ein, Neustart | Beide an | OK |
| A20 | Letzter Zustand, Neustart | Wie vorher | OK |

## B. Rollladen

| Nr | Test | Erwartet | Simuliert |
|---|---|---|---|
| B01 | Auf Rollladen umstellen, Relais 1 läuft | Relais aus, Position unbekannt | OK |
| B02 | Ganz auf | Nur Relais 1, endet nach der Laufzeit | OK |
| B03 | Meldung nach Auf | 100 %, offen | OK |
| B04 | Ganz zu | Nur Relais 2, 0 %, geschlossen | OK |
| B05 | Stopp auf halber Strecke | Steht bei etwa 50 % | OK |
| B06 | Positionen 30, 70, 30 % | Richtige Richtung, Position stimmt | OK |
| B07 | Richtungswechsel während der Fahrt | Pause 0,5 s, nie beide Relais | OK |
| B08 | Zu, obwohl schon zu | Kein Relais zieht an | OK |
| B09 | Stopp in der Umkehrpause | Bleibt stehen | OK |
| B10 | 24 Richtungswechsel in 1,7 s | Nie beide Relais, danach aus | OK |
| B11 | Position 150, abc, -5, leer | 150 gilt als 100, der Rest wird ignoriert | OK |
| B12 | Relais direkt schalten | Abgelehnt | OK |
| B13 | Bedienung über die Weboberfläche | Auf, Stopp, Position, Zu gehen | OK |
| B14 | Position während der Fahrt | Kommt jede Sekunde, steigt gleichmäßig | OK |
| B15 | Richtung tauschen | Relais, Laufzeiten und Position getauscht | OK |
| B16 | Richtung zurücktauschen | Wieder wie vorher | OK |
| B17 | Laufzeiten aus Home Assistant | Übernommen, mindestens 1 s | OK |
| B18 | Betriebsart während der Fahrt gewechselt | Relais aus | OK |
| B19 | 50 % bei unbekannter Position | Fährt erst ganz zu, dann auf 50 % | OK |
| B20 | Neustart im Stand | Position bleibt | OK |
| B21 | Neustart während der Fahrt | Relais aus, erreichte Position bleibt | OK |
| B22 | Laufzeit während der Fahrt geändert | Fahrt stoppt | OK |

## C. Eingänge

| Nr | Test | Erwartet | Simuliert | Echte Taste |
|---|---|---|---|---|
| C01 | 2 Relais, Schalter 1 | Jede Änderung schaltet Relais 1 um | OK | OK |
| C02 | 2 Relais, Schalter 2 | Jede Änderung schaltet Relais 2 um | OK | OK |
| C03 | 2 Relais, beide Schalter | Schalten unabhängig | OK | OK |
| C04 | 2 Relais, Schalter und Home Assistant gemischt | Wie eine Wechselschaltung | OK | OK |
| C05 | 2 Relais, Taster 1 | Schaltet beim Drücken um | OK | OK |
| C06 | 2 Relais, Taster 2 | Schaltet beim Drücken um | OK | OK |
| C07 | 2 Relais, Taster 1,5 s halten | Schaltet einmal, sofort | OK | OK |
| C08 | 2 Relais, Taster 3-mal schnell | Schaltet 3-mal | OK | – |
| C09 | Taster mehrfach 1, einzel | Relais 1 schaltet um | OK | OK |
| C10 | Taster mehrfach 1, doppel | Nur an Home Assistant | OK | OK |
| C11 | Taster mehrfach 1, dreifach | Nur an Home Assistant | OK | OK |
| C12 | Taster mehrfach 1, lang | Nur an Home Assistant | OK | OK |
| C13 | Taster mehrfach 2, einzel | Relais 2 schaltet um | OK | OK |
| C14 | Taster mehrfach 2, doppel | Nur an Home Assistant | OK | OK |
| C15 | Taster mehrfach 2, dreifach | Nur an Home Assistant | OK | OK |
| C16 | Taster mehrfach 2, lang | Nur an Home Assistant | OK | OK |
| C17 | 2 Relais, beide Taster zusammen | Kombi an Home Assistant, nichts schaltet | OK | verriegelt |
| C18 | Impuls 20 ms | Wird ignoriert | OK | – |
| C19 | Kurzer Druck 60 ms (mit echter Taste 100 ms) | Wird erkannt | OK | OK |
| C20 | 5 schnelle Klicks | Zählt als dreifach | OK | OK |
| C21 | Eingangsart „Aus“ | Nichts passiert | OK | OK |
| C22 | Rollladen, Schalter 1 | Fährt auf, solange er ein ist | OK | offen |
| C23 | Rollladen, Schalter 2 | Fährt zu, solange er ein ist | OK | offen |
| C24 | Rollladen, beide Schalter ein | Nie beide Relais | OK | verriegelt |
| C25 | Rollladen, Taster 1 zweimal | Fährt auf, dann Stopp | OK | offen |
| C26 | Rollladen, Taster 2, dann Taster 1 | Fährt zu, dann Stopp | OK | offen |
| C27 | Rollladen, Taster 1 einmal | Fährt ganz auf | OK | offen |
| C28 | Rollladen, mehrfach 1, einzel zweimal | Fährt auf, dann Stopp | OK | OK |
| C29 | Rollladen, mehrfach 2, einzel | Fährt ganz zu | OK | OK |
| C30 | Rollladen, doppel an 1 und an 2 | 50 % | OK | OK |
| C31 | Rollladen, dreifach bei 50 % und bei 30 % | Je 40 % | OK | OK |
| C32 | Rollladen, gekoppelt | Keine Geste an Home Assistant | OK | OK |
| C33 | Rollladen, lang 1 | Fährt auf bis zum Loslassen | OK | OK |
| C34 | Rollladen, lang 2 | Fährt zu bis zum Loslassen | OK | OK |
| C35 | Rollladen fährt, beide mehrfach-Taster zusammen | Stoppt und bleibt stehen | OK | verriegelt |
| C36 | 1 Taster, einzel zweimal | Fährt auf, dann Stopp | OK | offen |
| C37 | 1 Taster, einzel bei 100 % | Fährt ganz zu | OK | offen |
| C38 | 1 Taster an Eingang 2 | Verhält sich gleich | OK | offen |
| C39 | 1 Taster, doppel, dann dreifach | 50 %, dann 40 % | OK | offen |
| C40 | 1 Taster, lang | Fährt bis zum Loslassen | OK | offen |
| C41 | Rollladen 2 Taster einstellen | Eingang 2 gehört zum Paar | OK | – |
| C42 | 2 Taster: Auf, dann Zu | Fährt auf, dann Stopp | OK | OK |
| C43 | 2 Taster: Zu | Fährt ganz zu | OK | OK |
| C44 | 2 Taster: doppel auf, lang zu | 50 %, dann zu bis zum Loslassen | OK | OK |
| C45 | Rollladen steht, beide Taster zusammen | Nichts fährt | OK | verriegelt |
| C46 | Nicht gekoppelt, alle 8 Gesten | Alle an Home Assistant, kein Relais | OK | OK |
| C47 | Nicht gekoppelt, Kombi | Eine Kombi-Meldung | OK | verriegelt |
| C48 | Nicht gekoppelt, Schalter | Meldet ein und aus | OK | OK |
| C49 | Nicht gekoppelt, Taster | Meldet einzel | OK | OK |
| C50 | Haltezeit 300 ms | Druck von 0,4 s zählt als lang | OK | OK |
| C51 | Haltezeit 2 s | Druck von 1,5 s zählt als einzel | OK | offen |
| C52 | Lang erst beim Loslassen | Meldung kommt beim Loslassen | OK | OK |
| C53 | Kopplung und Eingangsart aus Home Assistant | Übernommen, ungültige Werte abgelehnt | OK | – |
| C54 | Rollladen fährt, beide einfachen Taster zusammen | Stoppt und bleibt stehen | OK | verriegelt |
| C55 | 2 Relais, Taster mehrfach gekoppelt, lang mit Dimmen in Home Assistant | Lampe dimmt bis zum Loslassen, Relais bleibt | OK | OK |
| C56 | Rollladen 0.1.7: Eingänge | Fest Öffnen und Schließen, keine Eingangsart mehr | OK | OK |
| C57 | Rollladen, Taster tauschen (Web und Home Assistant) | Eingang 1 schließt, Eingang 2 öffnet, Drehrichtung bleibt | OK | offen |
| C58 | Taster tauschen während der Fahrt oder bei gedrückter Taste | Stoppt, nichts fährt von selbst los | OK | offen |
| C59 | Tausch nach Neustart und Update von 0.1.6 | Bleibt erhalten, nach dem Update „normal“ | OK | offen |
| C60 | Von Rollladen auf 2 Relais und zurück | Eingangsarten für 2 Relais bleiben erhalten | OK | offen |
| C61 | Bedienung „Tippen und halten“ | Tippen fährt ganz, halten bis zum Loslassen | OK | OK |
| C62 | Bedienung „Nur tippen“ | Auch ein langer Druck fährt weiter, der nächste stoppt, doppelt 50 % | OK | OK |
| C63 | Bedienung „Nur halten“, auch getauscht | Fährt sofort und nur bis zum Loslassen, die zweite Taste stoppt | OK | offen |
| C64 | Bedienung bei gedrückter Taste umstellen | Stoppt, nichts fährt von selbst los | OK | offen |
| C65 | Bedienung aus Home Assistant und nach Neustart | Übernommen und erhalten | OK | OK |
| C66 | Bedienung „Tippen und halten, doppelt an HA“ | Doppelt und dreifach fahren nicht und kommen als Ereignis in Home Assistant an | OK | OK |

Seit 0.1.7 sind die Taster im Rollladenbetrieb vorgegeben. C22 bis C27, C36 bis C40 und C54 gelten deshalb nur bis 0.1.6.

## D. Messung, Schutz und Einmessung (simulierte Last, simulierter Motor)

| Nr | Test | Erwartet | Simuliert |
|---|---|---|---|
| D01 | Leistung je Kanal | Stimmt im Gerät und in Home Assistant | OK |
| D02 | Energiezähler | Zählt richtig (Abweichung 4 %) | OK |
| D03 | Überlast 2100 W | Beide aus nach 0,5 s, Meldung | OK |
| D04 | Neuer Befehl nach Überlast | Schaltet wieder | OK |
| D05 | Eigene Grenze 300 W | Löst dort aus | OK |
| D06 | 85 °C | Aus und gesperrt, auch für Taster | OK |
| D07 | Abkühlen | Bei 75 °C noch gesperrt, bei 65 °C frei | OK |
| D08 | Messchip antwortet nicht | Meldung, Schalten geht weiter | OK |
| D09 | Einmessen ohne Messchip | Abgelehnt | OK |
| D10 | Messchip wieder da | Erholt sich selbst | OK |
| D11 | Einmessung | 12,0 s auf und 11,1 s zu gemessen (Soll 12 und 11) | OK |
| D12 | Taste während der Einmessung | Bricht ab, alte Zeiten bleiben | OK |
| D13 | Abbrechen aus Home Assistant | Bricht ab | OK |
| D14 | Ganz auf mit Motor | Bis zum Endschalter, 100 % | OK |
| D15 | 40 % anfahren | Motor steht bei 40,8 % | OK |
| D16 | Motor bleibt unterwegs stehen | Fahrt endet mit Meldung | OK |
| D17 | Überlast während der Fahrt | Aus | OK |
| D18 | Einmessen ohne Motor | Fehlermeldung, Relais aus | OK |
| D19 | Energiezähler nach Neustart | Bleibt erhalten | OK |
| D20 | Verbrauch heute, Woche, Monat, Jahr und gesamt | Zählen gleich, Gerät und MQTT stimmen überein | OK |
| D21 | Neuer Tag | Nur „heute“ beginnt neu | OK |
| D22 | Neue Woche, neuer Monat, neues Jahr | Die passenden Zähler beginnen neu, „gesamt“ läuft weiter | OK |
| D23 | Uhr springt zurück | Kein Zähler beginnt neu | OK |
| D24 | Update von 0.1.2 auf 0.1.3 | Zählerstände und Position übernommen | OK |
| D25 | Rollladen in Home Assistant | Ein Gerät mit allen Entitäten | OK |
| D26 | 2 Relais in Home Assistant | Zwei Geräte, je Relais mit seinem Eingang | OK |
| D27 | Betriebsart hin und zurück | Entitäts-IDs unverändert | OK |
| D28 | Neustart ohne Änderung | Keine Entität wird neu angelegt | OK |

## E. System

| Nr | Test | Erwartet | Simuliert |
|---|---|---|---|
| E01 | Doppelklick während der Update-Prüfung | Kommt an, bis 4 s später | OK |
| E02 | MQTT-Befehl während der Update-Prüfung | Wird ausgeführt, bis 4 s später | OK |
| E03 | Passwort zu kurz, ohne, falsch, richtig | Nur das richtige öffnet, alles andere gesperrt | OK |
| E04 | Sicherung erstellen | Zugangsdaten nur verschlüsselt enthalten | OK |
| E05 | Sicherung einspielen | Stellt alles wieder her | OK |
| E06 | Verschlüsselte Sicherung | Falsches Passwort abgelehnt, richtiges geht | OK |
| E07 | Kaputte Eingaben | Abgelehnt, Einstellungen bleiben | OK |
| E08 | Zu große und zu kleine Werte | Werden begrenzt | OK |
| E09 | Name mit Umlauten und Sonderzeichen | Sauber gespeichert | OK |
| E10 | 3 Browser gleichzeitig, 8 Gesten | Alle Gesten richtig erkannt | OK |
| E11 | Ohne MQTT-Broker, 8 Klicks | Schalten im Gerät | OK |
| E12 | Broker wieder da | Meldet sich neu, keine alten Tastendrücke | OK |
| E13 | Werkseinstellung, dann Sicherung | Alles gelöscht, danach alles wieder da | OK |
| E14 | Upload mit falscher Prüfsumme oder falscher Datei | Abgelehnt, Gerät läuft weiter | OK |
| E15 | Abgebrochener und gleichzeitiger Upload | Kein Neustart, der zweite wird abgelehnt | OK |
| E16 | 24 abgebrochene Uploads | Kein Speicherverlust | OK |
| E17 | Vollständiger Upload | Startet, Einstellungen bleiben | OK |

## F. Home Assistant und Integration

| Nr | Test | Erwartet | Simuliert | Echte Taste |
|---|---|---|---|---|
| F01 | Eingang 1 einzel | Relaismodul K7 schaltet um | OK | OK |
| F02 | Eingang 1 doppel | Testlampe 1 auf 100 %, dann aus | OK | OK |
| F03 | Eingang 1 dreifach | Testlampe 1 auf 90 % | OK | OK |
| F04 | Eingang 1 lang | Dimmt bis zum Loslassen | OK | OK |
| F05 | Eingang 1 + 2 Kombi | Relaismodul K8 schaltet um, sonst nichts | OK | verriegelt |
| F06 | Eingang 2 einzel | Eigener Rollladen fährt, dann Stopp | OK | OK |
| F07 | Eingang 2 doppel | Eigener Rollladen auf 50 % | OK | OK |
| F08 | Eingang 2 dreifach | Eigener Rollladen von 50 auf 40 % | OK | OK |
| F09 | Eingang 2 lang | Eigener Rollladen fährt zu bis zum Loslassen | OK | OK |
| F10 | Einzel bei unbekannter Position | Fährt | OK | offen |
| F11 | Auf, Zu, Stopp und Position | Gerät und Anzeige stimmen | OK | – |
| F12 | Betriebsart umstellen und Relais schalten | Gerät und Anzeige stimmen | OK | – |
| F13 | Firmware-Update 0.1.0 auf 0.1.1 | Installiert in 51 s mit Fortschritt, Einstellungen bleiben | OK | – |
| F14 | Neustart-Knopf | Startet neu | OK | – |
| F15 | Eingangsart von „Taster mehrfach“ auf „Taster“ gestellt | Verknüpfte Geräte schalten nicht | OK | – |

## G. Nur am Gerät prüfbar

| Nr | Test | Erwartet | Ergebnis |
|---|---|---|---|
| G01 | Taster am Gerät, 2 Relais | Relais 1 schaltet um | offen |
| G02 | Taster am Gerät, Rollladen | Fährt, der nächste Druck stoppt | offen |
| G03 | Taster am Gerät während der Einmessung | Bricht ab | offen |
| G04 | Status-LED ohne WLAN und ohne MQTT | Blinkt schnell bzw. langsam | offen |
| G05 | Strom weg im Stand | Position und Relaiszustand bleiben | offen |
| G06 | Strom weg während der Fahrt | Relais aus, Position danach unbekannt | offen |
| G07 | 5-mal kurz Strom aus und ein | WLAN-Daten gelöscht, Setup-Netz erscheint | offen |
| G08 | WLAN fällt aus | Tasten schalten weiter, danach neu verbunden | offen |
| G09 | Echte Last an beiden Kanälen | Leistung und Energie stimmen | offen |
| G10 | Echter Rollladenmotor | Einmessung, Positionen und Endlagen stimmen | offen |

## H. Zeitschaltuhr

| Nr | Test | Erwartet | Ergebnis |
|---|---|---|---|
| H01 | 16 Schaltzeiten speichern, eine 17. anlegen | 16 gespeichert und sortiert, 17 abgelehnt | OK |
| H02 | Ungültige Pläne über Web und MQTT | Abgelehnt, der Plan bleibt | OK |
| H03 | Rollladen zur geplanten Minute auf 60 % | Fährt 0,8 s nach der vollen Minute, Position stimmt | OK |
| H04 | Pausierte Zeit und anderer Wochentag zur selben Minute | Schalten nicht | OK |
| H05 | 2 Relais: Relais 2 zur geplanten Minute an | Schaltet ein | OK |
| H06 | Betriebsart wechseln | Unpassende Zeiten bleiben gespeichert und werden übersprungen | OK |
| H07 | Schalter „Zeitschaltuhr“ und Sensor „Nächste Schaltung“ in Home Assistant | Pausiert und zeigt die nächste Zeit | OK |
| H08 | Neustart und Update | Plan bleibt | OK |
| H09 | Sicherung mit vollem Plan, offen und verschlüsselt | Plan kommt zurück, alte Sicherungen lassen ihn stehen | OK |
| H10 | Reiter „Zeitplan“: anlegen, ändern, speichern, pausieren | Kommt im Gerät an | OK |
| H11 | Zeitumstellung, Neustart in der Schaltminute, Uhr springt | Jede Zeit genau einmal | OK, am Rechner |
| H12 | Stromausfall ohne WLAN danach | Schaltet erst wieder mit Uhrzeit | OK, am Rechner |

## I. Ventile

| Nr | Test | Erwartet | Ergebnis |
|---|---|---|---|
| I01 | Höchstzeit 1 min, Ventil öffnen | Schließt nach 60 s | OK |
| I02 | Während der Zeit erneut öffnen | Zeit verlängert sich nicht | OK |
| I03 | MQTT-Server nicht erreichbar | Schließt trotzdem nach 60 s | OK |
| I04 | Neustart mit Einschaltverhalten „An“ | Ventil bleibt zu, das andere Relais geht an | OK |
| I05 | Gewerk bei offenem Ventil ändern | Ventil schließt | OK |
| I06 | Öffnen und Höchstzeit ändern aus Home Assistant | Kommt an, Home Assistant zeigt das Schließen | OK |
| I07 | Sicherung verschlüsselt zurückspielen | Höchstzeit kommt zurück | OK |
| I08 | Öffnen über den Taster am Eingang | Schließt nach der Höchstzeit | offen |
| I09 | Echtes Wasserventil, mehrere Stunden | Schließt nach der Höchstzeit | offen |

## Gefundene Fehler

| Fehler | Test | Ursache | Stand |
|---|---|---|---|
| Beide Taster während der Fahrt gedrückt: Rollladen stoppt und fährt danach wieder los | C35 | Der erste Druck stoppte, der zweite galt als neuer Fahrbefehl | Behoben in 0.1.1 |
| 2 Relais mit „Taster mehrfach“: Halten dimmt die Lampe in Home Assistant nicht | C55 | Der Tastenzustand gekoppelter Eingänge wurde immer als „aus“ gemeldet, erst mit echter Taste aufgefallen | Behoben in 0.1.2 |
| Integration fragt bei den Ausgängen nach einer Taster-Zuordnung, bei den Eingängen gäbe es eine zweite Firmware-Anzeige | Einrichtung | Das Gerät meldet sich als zwei Teile, die Integration trennte sie nicht | Behoben in Integration 0.1.44 |
| Eingangsart umgestellt: Testlampe 1 ging von selbst an | F15 | Doppel- und Dreifach-Taste verschwinden dabei aus Home Assistant, die Automation wertete das als Druck | Behoben in Integration 0.1.45, nachgetestet |
| 2 Taster als Rollladen: „Schließen“ kannte doppelt, dreifach und halten nicht, sondern fuhr sofort ganz zu | C57 | Der zweite Taster des Paars galt als einfacher Taster | Behoben in 0.1.7 |

Einmal kam eine Kombi über Home Assistant erst nach 13 s an (F05). Bei 8 Wiederholungen reagierte sie sofort, die Ursache ist nicht geklärt.
