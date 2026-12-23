// WLAN suchen und verbinden, ohne zu warten: Taster und Rollladen laufen dabei weiter.
// Genommen wird der stärkste Zugangspunkt beider Netze, klappt es dort nicht, der nächste.
// ESP8266WiFiMulti blockiert dagegen und schreibt über seinen Speicher hinaus, sobald mehr Zugangspunkte
// gefunden werden als Netze eingetragen sind. Ohne Arduino-Abhängigkeit, damit es am Rechner testbar ist.
#pragma once
#include <stdint.h>
#include <string.h>

struct WifiCell {
  uint8_t bssid[6];
  uint8_t channel;  // 0 = verstecktes Netz, Zugangspunkt unbekannt
  int8_t rssi;
  uint8_t net;
};

struct WifiJoin {
  static const uint8_t CELLS = 8;
  enum State : uint8_t { IDLE, SCAN, JOIN };
  enum : int { SCANNING = -1 };  // sonst Anzahl gefundener Zugangspunkte, < -1 = Suche fehlgeschlagen

  void (*startScan)() = nullptr;
  int (*scanCount)() = nullptr;
  bool (*scanCell)(int i, WifiCell &c) = nullptr;  // false = keines unserer Netze
  void (*endScan)() = nullptr;
  void (*join)(const WifiCell &c) = nullptr;
  bool (*failed)() = nullptr;  // Verbindung endgültig abgelehnt
  bool have[2] = {false, false};

  WifiCell cells[CELLS];
  uint8_t cnt = 0, at = 0;
  State state = IDLE;
  uint32_t since = 0;
  bool tried = false;

  // Sortiert nach Stärke einfügen, sind alle Plätze belegt, fällt der schwächste heraus
  void add(const WifiCell &c) {
    if (cnt == CELLS && cells[CELLS - 1].rssi >= c.rssi) return;
    uint8_t k = cnt < CELLS ? cnt++ : CELLS - 1;
    for (; k > 0 && cells[k - 1].rssi < c.rssi; k--) cells[k] = cells[k - 1];
    cells[k] = c;
  }

  void next(uint32_t now) {
    since = now;
    if (at >= cnt) {
      state = IDLE;
      return;
    }
    state = JOIN;
    join(cells[at++]);
  }

  // Solange verbunden. Nach einem Abriss bleiben so 5 s für die selbsttätige Wiederverbindung
  void connected(uint32_t now) {
    if (state == SCAN) endScan();
    state = IDLE;
    since = now;
    tried = true;
  }

  // Solange nicht verbunden. pauseMs = Abstand zwischen zwei Suchen
  void tick(uint32_t now, uint32_t pauseMs) {
    if (!have[0] && !have[1]) return;
    if (state == IDLE) {
      if (tried && now - since < pauseMs) return;
      tried = true;
      since = now;
      cnt = at = 0;
      state = SCAN;
      startScan();
    } else if (state == SCAN) {
      const int n = scanCount();
      if (n == SCANNING && now - since < 10000) return;
      bool seen[2] = {!have[0], !have[1]};
      for (int i = 0; i < n; i++) {
        WifiCell c;
        if (!scanCell(i, c)) continue;
        seen[c.net] = true;
        add(c);
      }
      endScan();
      for (uint8_t k = 0; k < 2; k++) {
        if (seen[k]) continue;
        WifiCell c;
        memset(&c, 0, sizeof(c));
        c.rssi = -127;
        c.net = k;
        if (cnt == CELLS) cnt--;  // verstecktes Netz bekommt immer einen Platz
        add(c);
      }
      next(now);
    } else if (now - since > 10000 || (now - since > 500 && failed())) {
      next(now);
    }
  }
};
