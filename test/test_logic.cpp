// Prüft die Ablauflogik am Rechner: c++ -std=c++17 -Wall -Wextra test/test_logic.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>
#include "../src/logic.h"

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FEHLER %s:%d: %s\n", __func__, __LINE__, #c); } } while (0)
#define NEAR(a, b, d) do { checks++; if (fabs((double)(a) - (double)(b)) > (d)) { fails++; printf("FEHLER %s:%d: %s = %.2f, erwartet %.2f\n", __func__, __LINE__, #a, (double)(a), (double)(b)); } } while (0)

static bool r1, r2;
static uint32_t now, lastOff1, lastOff2, minDead;
static bool bothOn;
static void relays(bool a, bool b) {
  if (a && b) bothOn = true;
  if (r1 && !a) lastOff1 = now;
  if (r2 && !b) lastOff2 = now;
  if (a && !r1 && lastOff2) minDead = std::min(minDead, now - lastOff2);
  if (b && !r2 && lastOff1) minDead = std::min(minDead, now - lastOff1);
  r1 = a;
  r2 = b;
}

struct Rig {
  Cover c;
  double phys = 0;              // echte Position 0..100
  double up = 12.0, down = 11.0;  // echte Laufzeit in Sekunden
  bool present = true, meter = true, wiredSwap = false, noEnd = false;
  double watts = 120, jamAt = -1;
  float meas = 0;
  Rig(uint32_t start = 1000) {
    r1 = r2 = bothOn = false;
    lastOff1 = lastOff2 = 0;
    minDead = 1u << 30;
    now = start;
    c.relays = relays;
  }
  uint32_t tickN = 0;
  void run(uint32_t ms) {
    for (uint32_t k = 0; k < ms; k += 10) {
      now += 10;
      const bool u = wiredSwap ? r2 : r1, d = wiredSwap ? r1 : r2;
      double p = 0;
      if (present && (u || d)) {
        const bool atEnd = !noEnd && ((u && phys >= 100) || (d && phys <= 0));
        const bool jam = jamAt >= 0 && fabs(phys - jamAt) < 0.2;
        if (!atEnd && !jam) {
          p = watts;
          phys += u ? 1.0 / up : -1.0 / down;
          if (phys > 100) phys = 100;
          if (phys < 0) phys = 0;
        }
      }
      if (++tickN % 50 == 0) meas = (float)p;  // der Messchip wird alle 500 ms gelesen
      c.tick(now, meas, meter);
    }
  }
  void idle(uint32_t limit = 200000) {
    for (uint32_t k = 0; k < limit && (c.moving() || c.calibrating()); k += 50) run(50);
  }
};

static void einmessen() {
  for (double start : {0.0, 40.0, 100.0}) {
    Rig r;
    r.phys = start;
    r.c.startCal(now, true);
    r.idle();
    CHECK(r.c.cal == CAL_DONE);
    NEAR(r.c.tOpen, 12000, 600);
    NEAR(r.c.tClose, 11000, 600);
    CHECK(r.c.pos == 0 && r.phys == 0);
    CHECK(!r1 && !r2 && !bothOn);
    CHECK(minDead >= DEAD_MS);
    // danach stimmen die Positionen
    r.c.go(now, 50);
    r.idle();
    NEAR(r.phys, 50, 5);
    NEAR(r.c.pos, 50, 0.1);
    r.c.go(now, 20);
    r.idle();
    NEAR(r.phys, 20, 6);
    r.c.open(now);
    r.idle();
    CHECK(r.c.pos == 100 && r.phys == 100);
  }
}

static void einmessen_fehler() {
  { Rig r; r.present = false; r.c.startCal(now, true); r.idle(); CHECK(r.c.cal == CAL_NO_MOTOR); CHECK(!r1 && !r2); CHECK(r.c.tOpen == 20000); }
  { Rig r; r.noEnd = true; r.phys = 50; r.c.startCal(now, true); r.idle(); CHECK(r.c.cal == CAL_NO_END); CHECK(!r1 && !r2); }
  { Rig r; r.c.startCal(now, false); CHECK(r.c.cal == CAL_NO_METER); CHECK(!r1 && !r2); }
  { Rig r; r.phys = 50; r.c.startCal(now, true); r.run(3000); CHECK(r1 || r2); r.meter = false; r.run(20); CHECK(r.c.cal == CAL_NO_METER); CHECK(!r1 && !r2); }
  { Rig r; r.phys = 50; r.c.startCal(now, true); r.run(4000); r.c.stop(now); CHECK(r.c.cal == CAL_ABORTED); CHECK(!r1 && !r2); CHECK(r.c.pos < 0); r.run(60000); CHECK(!r1 && !r2); }
  // Neuer Fahrbefehl bricht ab und fährt danach mit Umkehrpause
  { Rig r; r.phys = 50; r.c.startCal(now, true); r.run(4000); r.c.open(now); CHECK(r.c.cal == CAL_ABORTED); r.idle(); CHECK(r.c.pos == 100); CHECK(minDead >= DEAD_MS); }
  // in jeder Phase abbrechen: nie zu kurze Umkehr
  for (uint32_t t = 100; t < 40000; t += 170) { Rig r; r.phys = 30; r.c.startCal(now, true); r.run(t); r.c.open(now); r.run(700); r.c.close(now); r.run(1000); CHECK(!bothOn && minDead >= DEAD_MS); }
}

static void fahren() {
  Rig r;
  r.phys = 0; r.c.pos = 0; r.c.tOpen = 12000; r.c.tClose = 11000; r.c.calibrated = true;
  r.c.open(now);
  CHECK(r1 && !r2);  // ruhend: sofort los
  r.run(6000);
  NEAR(r.c.livePos(now), 50, 2);
  r.c.stop(now);
  CHECK(!r1 && !r2);
  NEAR(r.c.pos, 50, 2);
  r.c.close(now);
  CHECK(!r2);  // Umkehrpause
  r.run(490); CHECK(!r2);
  r.run(20); CHECK(r2 && !r1);
  r.idle();
  CHECK(r.c.pos == 0 && r.phys == 0);
  // in der Endlage nicht noch einmal
  r.c.close(now); CHECK(!r1 && !r2 && !r.c.moving());
  // Umkehr während der Fahrt
  r.c.open(now); r.run(3000); r.c.close(now); CHECK(!r1 && !r2); r.idle(); CHECK(r.c.pos == 0 && r.phys == 0);
  // gleiche Richtung, neues Ziel ohne Anhalten
  r.c.open(now); r.run(2000); r.c.go(now, 50); CHECK(r1); r.idle(); NEAR(r.phys, 50, 3); NEAR(r.c.pos, 50, 0.1);
  CHECK(minDead >= DEAD_MS && !bothOn);
}

static void unbekannte_position() {
  Rig r;
  r.phys = 70; r.c.tOpen = 12000; r.c.tClose = 11000;
  r.c.go(now, 30);
  CHECK(r2);  // erst ganz zu
  r.idle();
  NEAR(r.phys, 30, 4); NEAR(r.c.pos, 30, 0.1);
  Rig s;
  s.phys = 60; s.c.close(now); s.run(2000); s.c.stop(now);
  CHECK(s.c.pos < 0);  // bleibt unbekannt
}

static void ohne_messung() {
  Rig r;
  r.meter = false; r.phys = 0; r.c.pos = 0; r.c.tOpen = 12000; r.c.tClose = 11000;
  r.c.open(now); r.run(11900); CHECK(r1); r.run(200); CHECK(!r1); CHECK(r.c.pos == 100);
  Rig s;  // Motor fehlt: nach der Laufzeit aus
  s.present = false; s.c.pos = 0; s.c.tOpen = 5000; s.c.open(now); s.run(5100); CHECK(!r1 && s.c.pos == 100);
}

static void nachlauf_und_grenze() {
  Rig r;  // eingestellte Zeit 10 % zu kurz: bis zum Endschalter
  r.c.pos = 0; r.c.tOpen = 10800; r.c.open(now); r.idle(); CHECK(r.phys == 100 && r.c.pos == 100);
  Rig s;  // kein Endschalter: spätestens 10 % und 2 s nach der Laufzeit aus
  s.noEnd = true; s.c.pos = 0; s.c.tOpen = 10000; s.c.open(now); s.run(13100); CHECK(!r1);
  Rig t;  // nicht eingemessen, Standardzeit viel zu lang: Endlage über den Motor erkannt
  t.c.pos = 0; t.c.open(now); t.run(14500); CHECK(!r1 && t.c.pos == 100);
}

static void klemmt() {
  Rig r;
  r.c.pos = 0; r.c.tOpen = 12000; r.c.tClose = 11000; r.c.calibrated = true; r.jamAt = 40;
  r.c.open(now); r.idle();
  CHECK(!r1); CHECK(r.c.msg == CM_EARLY); NEAR(r.c.pos, 40, 6);
}

static void richtung_getauscht() {
  Rig r;
  r.wiredSwap = true; r.phys = 50;
  r.c.setSwap(now, true);
  r.c.startCal(now, true); r.idle();
  CHECK(r.c.cal == CAL_DONE); NEAR(r.c.tOpen, 12000, 600); NEAR(r.c.tClose, 11000, 600); CHECK(r.phys == 0);
  Rig s;  // falsch herum eingemessen, danach getauscht: Zeiten und Position ziehen mit
  s.wiredSwap = true; s.phys = 50;
  s.c.startCal(now, true); s.idle(); CHECK(s.phys == 100 && s.c.pos == 0);
  s.c.setSwap(now, true);
  CHECK(s.c.pos == 100); NEAR(s.c.tOpen, 12000, 600); NEAR(s.c.tClose, 11000, 600);
}

static void zeitueberlauf() {
  Rig r(0xFFFFE000u);
  r.c.pos = 0; r.c.tOpen = 12000; r.c.tClose = 11000;
  r.c.open(now); r.run(6000); r.c.close(now); r.idle(); CHECK(r.phys == 0 && r.c.pos == 0); CHECK(!bothOn);
  Rig s(0xFFFFE000u);
  s.phys = 30; s.c.startCal(now, true); s.idle(); CHECK(s.c.cal == CAL_DONE);
}

static void zufall() {
  srand(7);
  for (int n = 0; n < 400; n++) {
    Rig r(rand());
    lastOff1 = lastOff2 = 0;
    r.phys = rand() % 101;
    for (int k = 0; k < 40; k++) {
      switch (rand() % 7) {
        case 0: r.c.open(now); break;
        case 1: r.c.close(now); break;
        case 2: r.c.stop(now); break;
        case 3: r.c.go(now, rand() % 101); break;
        case 4: r.c.startCal(now, rand() % 4 != 0); break;
        case 5: r.c.setSwap(now, rand() % 2); break;
        case 6: r.meter = rand() % 5 != 0; break;
      }
      r.run(rand() % 6000);
    }
    CHECK(!bothOn);
    CHECK(minDead >= DEAD_MS);
    r.idle();
    CHECK(!r1 && !r2);
  }
}

// ---------------------------------------------------------------- Tasten
static std::vector<std::string> ev;
static std::string joined() { std::string s; for (auto &e : ev) s += (s.empty() ? "" : " ") + e; ev.clear(); return s; }
static Keys *gk;
static bool eatNext = false;
static void onEdge(uint8_t i, bool a) { ev.push_back((a ? "+" : "-") + std::to_string(i + 1)); if (a && eatNext) { eatNext = false; gk->consume(i); } }
static void onGesture(uint8_t i, const char *e) { ev.push_back(std::string(e) + std::to_string(i + 1)); }
static void onHeld(uint8_t i, bool s) { ev.push_back((s ? "halt" : "los") + std::to_string(i + 1)); }
static void onKombi(uint8_t, uint8_t) { ev.push_back("kombi"); }
struct KeyRig {
  Keys k; uint32_t t = 5000;
  KeyRig(bool taster, bool multi) { for (int i = 0; i < 2; i++) { k.taster[i] = taster; k.multi[i] = multi; } k.edge = onEdge; k.gesture = onGesture; k.held = onHeld; k.kombi = onKombi; gk = &k; ev.clear(); }
  void put(uint8_t in, uint32_t ms) { for (uint32_t x = 0; x < ms; x += 10) { k.step(in, t); t += 10; } }
  void clicks(uint8_t in, int n) { while (n--) { put(in, 120); put(0, 150); } put(0, 600); }
};

static void tasten() {
  { KeyRig r(true, true); r.clicks(1, 1); CHECK(joined() == "+1 -1 single1"); r.clicks(1, 2); CHECK(joined() == "+1 -1 +1 -1 double1"); r.clicks(2, 3); CHECK(joined() == "+2 -2 +2 -2 +2 -2 triple2"); }
  { KeyRig r(true, true); r.put(1, 1200); CHECK(joined() == "+1 halt1 long1"); r.put(0, 600); CHECK(joined() == "-1 los1"); }
  { KeyRig r(true, true); r.k.longRelease = true; r.put(1, 1200); CHECK(joined() == "+1 halt1"); r.put(0, 600); CHECK(joined() == "-1 los1 long1"); }
  { KeyRig r(true, false); r.put(1, 100); r.put(0, 60); CHECK(joined() == "+1 -1 single1"); }
  { KeyRig r(true, true); r.put(1, 100); r.put(3, 1500); r.put(2, 100); r.put(0, 800); CHECK(joined() == "+1 +2 kombi -1 -2"); }
  { KeyRig r(true, true); r.put(1, 500); r.put(3, 100); r.put(0, 800); CHECK(joined() == "+1 +2 -1 -2 single1 single2"); }
  { KeyRig r(false, false); r.put(1, 900); r.put(0, 900); CHECK(joined() == "+1 -1"); }
  { KeyRig r(true, true); r.put(1, 30); r.put(0, 100); CHECK(joined() == ""); }  // prellt
  { KeyRig r(true, true); eatNext = true; r.put(1, 1500); r.put(0, 800); CHECK(joined() == "+1 -1"); r.clicks(1, 1); CHECK(joined() == "+1 -1 single1"); }
  { KeyRig r(true, true); eatNext = true; r.put(1, 100); r.put(3, 100); r.put(0, 800); CHECK(joined() == "+1 +2 kombi -1 -2"); r.clicks(2, 1); CHECK(joined() == "+2 -2 single2"); }
  { KeyRig r(true, true); r.k.init(1); r.t = 5; r.put(3, 200); r.put(0, 800); CHECK(joined() == "+2 -1 -2 single2"); }
  { KeyRig r(true, true); r.k.init(1); r.put(1, 2000); CHECK(joined() == ""); r.put(0, 800); CHECK(joined() == "-1"); r.clicks(1, 1); CHECK(joined() == "+1 -1 single1"); }
  { KeyRig r(true, true); r.k.enabled[0] = false; r.clicks(1, 2); r.put(1, 1500); r.put(0, 500); CHECK(joined() == ""); }
}

// Vergleich mit dem Kalender des Rechners, 2024 bis 2099
static void zeitraeume() {
  time_t t = 1704110400;  // 1.1.2024 12:00 UTC
  struct tm a = *gmtime(&t);
  while (true) {
    t += 86400;
    const struct tm b = *gmtime(&t);
    if (b.tm_year >= 200) break;
    const uint8_t want = 1 | (b.tm_wday == 1 ? 2 : 0) | (b.tm_mday == 1 ? 4 : 0) | (b.tm_yday == 0 ? 8 : 0);
    CHECK(periodsOver(dayNumber(a.tm_year, a.tm_yday), dayNumber(b.tm_year, b.tm_yday)) == want);
    a = b;
  }
  const auto day = [](int y, int m, int d) {
    struct tm x = {};
    x.tm_year = y - 1900; x.tm_mon = m - 1; x.tm_mday = d; x.tm_hour = 12;
    const time_t u = timegm(&x);
    x = *gmtime(&u);
    return dayNumber(x.tm_year, x.tm_yday);
  };
  CHECK(periodsOver(day(2026, 12, 24), day(2026, 12, 24)) == 0);
  CHECK(periodsOver(0, day(2026, 12, 24)) == 0);
  CHECK(periodsOver(day(2026, 12, 24), 0) == 0);
  CHECK(periodsOver(day(2026, 12, 24), day(2026, 12, 23)) == 0);  // Uhr springt zurück
  CHECK(periodsOver(day(2026, 12, 24), day(2026, 12, 27)) == 1);  // 3 Tage ohne Strom, gleiche Woche
  CHECK(periodsOver(day(2026, 12, 24), day(2026, 12, 30)) == 3);
  CHECK(periodsOver(day(2026, 12, 31), day(2027, 1, 1)) == 13);   // Freitag: die Woche läuft über Neujahr weiter
  CHECK(periodsOver(day(2026, 1, 15), day(2027, 1, 15)) == 15);   // genau ein Jahr später
}

int main() {
  einmessen(); einmessen_fehler(); fahren(); unbekannte_position(); ohne_messung(); nachlauf_und_grenze(); klemmt();
  richtung_getauscht(); zeitueberlauf(); zufall(); tasten(); zeitraeume();
  printf("%d Prüfungen, %d Fehler\n", checks, fails);
  return fails ? 1 : 0;
}
