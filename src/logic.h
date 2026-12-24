// Ablauflogik ohne Hardware: Rollladen (Zeit und Motorleistung), Einmessung, Tastenmuster.
// Frei von Arduino-Aufrufen, damit sie am Rechner mit einem simulierten Motor testbar ist (test/).
#pragma once
#include <math.h>
#include <stdint.h>

// ---------------------------------------------------------------- Rollladen
static const float MOTOR_W = 5.0f;            // darunter gilt der Motor als stehend
static const uint32_t MOTOR_IDLE_MS = 1500;   // so lange muss er stehen
static const uint32_t DEAD_MS = 500;          // Pause zwischen Aus und Ein der Relais (Umkehr)
static const uint32_t CAL_PAUSE_MS = 1000;    // Pause vor jeder Einmess-Fahrt
static const uint32_t CAL_SPINUP_MS = 3000;   // danach muss der Motor laufen
static const uint32_t CAL_MAX_MS = 120000;    // längste Fahrt beim Einmessen
static const float EARLY_PCT = 30.0f;         // Motor steht so weit vor dem Ziel: vorzeitig gestoppt

enum CoverMsg : uint8_t { CM_NONE = 0, CM_EARLY };
enum CalState : uint8_t {
  CAL_IDLE = 0, CAL_DOWN, CAL_UP, CAL_DOWN2, CAL_DONE, CAL_ABORTED, CAL_NO_METER, CAL_NO_MOTOR, CAL_NO_END, CAL_BLOCKED
};

struct Cover {
  // Einstellungen
  uint32_t tOpen = 20000, tClose = 20000;
  bool swap = false;
  bool calibrated = false;
  // Relais setzen: nie beide gleichzeitig
  void (*relays)(bool r1, bool r2) = nullptr;

  // Zustand
  float pos = -1;         // 0 = zu, 100 = offen, -1 unbekannt
  int8_t dir = 0;         // 1 auf, -1 zu, 0 steht (auch während der Umkehrpause gesetzt)
  bool energized = false;
  bool changed = false;   // Zustand melden
  CoverMsg msg = CM_NONE;
  CalState cal = CAL_IDLE;
  float calUp = 0, calDown = 0;  // gemessene Sekunden

  bool moving() const { return dir != 0; }
  bool calibrating() const { return cal == CAL_DOWN || cal == CAL_UP || cal == CAL_DOWN2; }
  uint32_t runtime(bool open) const { return open ? tOpen : tClose; }

  float livePos(uint32_t now) const {
    if (calibrating() || !dir || !energized) return pos;
    float p = from + (dir > 0 ? 1 : -1) * (float)(now - startAt) * 100.0f / (float)runtime(dir > 0);
    return p < 0 ? 0 : (p > 100 ? 100 : p);
  }

  void open(uint32_t now) { go(now, 100); }
  void close(uint32_t now) { go(now, 0); }

  // Auf eine Position fahren. Ist die aktuelle unbekannt, vorher ganz zu
  void go(uint32_t now, float target) {
    if (calibrating()) abortCal(now, CAL_ABORTED);
    target = target < 0 ? 0 : (target > 100 ? 100 : target);
    after = -1;
    if (pos < 0 && !dir && target > 0 && target < 100) {
      after = target;
      target = 0;
    }
    if (dir && energized) {
      const float p = livePos(now);
      const int8_t want = target >= 100 ? 1 : (target <= 0 ? -1 : (target > p ? 1 : -1));
      if (want == dir) {
        goal = target;
        changed = true;
        return;
      }
      halt(now, true);
    } else if (dir) {
      halt(now, false);  // noch in der Umkehrpause: neu entscheiden
    }
    // Schon in der Endlage: Relais nicht noch einmal anziehen
    if (pos >= 0 && fabsf(pos - target) < 0.5f) {
      changed = true;
      return;
    }
    dir = target >= 100 ? 1 : (target <= 0 ? -1 : (target > pos ? 1 : -1));
    goal = target;
    msg = CM_NONE;
    changed = true;
    tryEnergize(now);
  }

  void stop(uint32_t now) {
    if (calibrating()) {
      abortCal(now, CAL_ABORTED);
      return;
    }
    after = -1;
    halt(now, true);
  }

  void startCal(uint32_t now, bool meterOk) {
    halt(now, true);
    after = -1;
    msg = CM_NONE;
    changed = true;
    if (!meterOk) {
      cal = CAL_NO_METER;
      return;
    }
    cal = CAL_DOWN;
    calPrep(now);
  }

  void abortCal(uint32_t now, CalState why) {
    if (!calibrating()) return;
    off(now);
    cal = why;
    pos = -1;  // wo der Behang steht, ist nach einem Abbruch nicht bekannt
    changed = true;
  }

  // power: Summe beider Kanäle in Watt. ok = Messchip liefert Werte
  void tick(uint32_t now, float power, bool ok) {
    if (calibrating()) {
      calTick(now, power, ok);
      return;
    }
    if (!dir) return;
    if (!energized) {
      tryEnergize(now);
      return;
    }
    const uint32_t el = now - startAt;
    trackMotor(now, power, ok);
    const bool open = dir > 0;
    const float dist = fabsf(goal - from);
    const uint32_t need = (uint32_t)(dist * (float)runtime(open) / 100.0f);
    const bool end = goal <= 0 || goal >= 100;

    if (seen && idle(now) && el > MOTOR_IDLE_MS) {
      // Der Motor hat selbst abgeschaltet (Endschalter)
      float at = from + (open ? 1 : -1) * (float)(lowSince - startAt) * 100.0f / (float)runtime(open);
      at = at < 0 ? 0 : (at > 100 ? 100 : at);
      const float missing = fabsf((open ? 100.0f : 0.0f) - at);
      if (known && calibrated && missing > EARLY_PCT) {
        finish(now, at);
        msg = CM_EARLY;
        after = -1;
      } else {
        finish(now, open ? 100 : 0);
      }
      return;
    }
    if (end) {
      // Läuft der Motor noch, bis zum Endschalter weiterfahren, höchstens 10 % und 2 s länger
      const uint32_t limit = (ok && seen && power >= MOTOR_W) ? need + runtime(open) / 10 + 2000 : need;
      if (el >= limit) finish(now, goal);
    } else if (el >= need) {
      finish(now, goal);
    }
  }

  // Drehrichtung getauscht: Laufzeiten und Position gehören jetzt zur anderen Richtung
  void setSwap(uint32_t now, bool v) {
    if (v == swap) return;
    stop(now);
    swap = v;
    const uint32_t t = tOpen;
    tOpen = tClose;
    tClose = t;
    if (pos >= 0) pos = 100 - pos;
    changed = true;
  }

 private:
  float goal = 0, from = 0, after = -1;
  bool known = false;
  uint32_t startAt = 0, offAt = 0;
  bool wasOn = false;  // offAt gültig
  bool seen = false, low = false;
  uint32_t lowSince = 0;

  void drive(bool up, uint32_t now) {
    const bool first = up != swap;
    relays(first, !first);
    energized = true;
    startAt = now;
    seen = false;
    low = false;
  }
  void off(uint32_t now) {
    relays(false, false);
    if (energized) {
      offAt = now;
      wasOn = true;
    }
    energized = false;
    dir = 0;
  }
  void tryEnergize(uint32_t now) {
    if (wasOn && now - offAt < DEAD_MS) return;
    wasOn = false;
    known = pos >= 0;
    from = known ? pos : (dir > 0 ? 0.0f : 100.0f);
    drive(dir > 0, now);
    changed = true;
  }
  void halt(uint32_t now, bool update) {
    if (!dir) return;
    if (energized && update) {
      const float p = livePos(now);
      // Endlage gilt erst nach der vollen Fahrt, sonst ließe sich der Rest nicht mehr nachfahren
      pos = known ? (p < 1 ? 1 : (p > 99 ? 99 : p)) : -1;
    }
    off(now);
    changed = true;
  }
  void finish(uint32_t now, float p) {
    pos = p;
    off(now);
    changed = true;
    if (after >= 0) {
      const float t = after;
      after = -1;
      go(now, t);
    }
  }
  void trackMotor(uint32_t now, float power, bool ok) {
    if (!ok) {
      low = false;
      return;
    }
    if (power >= MOTOR_W) {
      seen = true;
      low = false;
    } else if (!low) {
      low = true;
      lowSince = now;
    }
  }
  bool idle(uint32_t now) const { return low && now - lowSince >= MOTOR_IDLE_MS; }

  void calPrep(uint32_t now) {
    relays(false, false);
    if (energized) {
      offAt = now;
      wasOn = true;
    }
    energized = false;
    startAt = now;
    dir = cal == CAL_UP ? 1 : -1;
    changed = true;
  }
  void calTick(uint32_t now, float power, bool ok) {
    if (!ok) {
      abortCal(now, CAL_NO_METER);
      return;
    }
    if (!energized) {
      if (now - startAt >= CAL_PAUSE_MS) drive(dir > 0, now);
      return;
    }
    trackMotor(now, power, ok);
    const uint32_t el = now - startAt;
    if (el < CAL_SPINUP_MS) return;
    if (!idle(now)) {
      if (el >= CAL_MAX_MS) abortCal(now, CAL_NO_END);
      return;
    }
    if (cal == CAL_DOWN) {  // war schon unten oder ist jetzt unten
      cal = CAL_UP;
      calPrep(now);
      return;
    }
    if (!seen) {
      abortCal(now, CAL_NO_MOTOR);
      return;
    }
    const uint32_t t = (lowSince - startAt + 50) / 100 * 100;
    if (cal == CAL_UP) {
      upMs = t;
      cal = CAL_DOWN2;
      calPrep(now);
      return;
    }
    off(now);
    tOpen = upMs < 1000 ? 1000 : upMs;
    tClose = t < 1000 ? 1000 : t;
    calUp = tOpen / 1000.0f;
    calDown = tClose / 1000.0f;
    calibrated = true;
    pos = 0;
    cal = CAL_DONE;
    changed = true;
  }
  uint32_t upMs = 0;
};

// ---------------------------------------------------------------- Tastenmuster (wie beim 16-Kanal-Eingang)
static const uint8_t NUM_IN = 2;
static const uint32_t GESTURE_GAP_MS = 400;  // Pause, nach der ein Muster abgeschlossen ist
static const uint32_t KOMBI_WINDOW_MS = 300;

struct Keys {
  // Je Eingang: Taster (sonst Schalter) und mehrere Gesten
  bool taster[NUM_IN] = {false, false};
  bool multi[NUM_IN] = {false, false};
  bool enabled[NUM_IN] = {true, true};
  uint16_t holdMs = 800;
  bool longRelease = false;
  bool on[NUM_IN] = {false, false};  // entprellter Zustand

  void (*edge)(uint8_t i, bool active) = nullptr;
  void (*gesture)(uint8_t i, const char *ev) = nullptr;
  void (*held)(uint8_t i, bool start) = nullptr;  // Haltezeit erreicht bzw. danach losgelassen
  void (*kombi)(uint8_t a, uint8_t b) = nullptr;

  // Beim Start den vorhandenen Pegel übernehmen: ein eingeschalteter Schalter ist kein Tastendruck
  void init(uint8_t in) {
    for (uint8_t i = 0; i < NUM_IN; i++) {
      on[i] = (in >> i) & 1;
      consumed[i] = paired[i] = on[i];
      cnt[i] = clicks[i] = 0;
      holding[i] = false;
    }
  }
  // Diesen Druck nicht weiter auswerten (hat z. B. schon den Rollladen gestoppt)
  void consume(uint8_t i) {
    consumed[i] = true;
    clicks[i] = 0;
  }

  // Alle 10 ms mit dem gelesenen Pegel aufrufen. 5 gleiche Werte hintereinander gelten als stabil
  void step(uint8_t in, uint32_t now) {
    for (uint8_t i = 0; i < NUM_IN; i++) {
      const bool active = (in >> i) & 1;
      if (active != on[i]) {
        if (++cnt[i] >= 5) {
          cnt[i] = 0;
          on[i] = active;
          if (active) press(i, now);
          else release(i, now);
        }
      } else {
        cnt[i] = 0;
      }
      if (!enabled[i] || !taster[i] || !multi[i] || consumed[i]) continue;
      if (on[i] && !holding[i] && now - pressAt[i] >= holdMs) {
        holding[i] = true;
        clicks[i] = 0;
        if (held) held(i, true);
        if (!longRelease) gesture(i, "long");
      }
      if (!on[i] && clicks[i] && now - releaseAt[i] >= GESTURE_GAP_MS) {
        const uint8_t c = clicks[i];
        clicks[i] = 0;
        gesture(i, c == 1 ? "single" : (c == 2 ? "double" : "triple"));
      }
    }
  }

 private:
  uint8_t cnt[NUM_IN] = {0, 0}, clicks[NUM_IN] = {0, 0};
  uint32_t pressAt[NUM_IN] = {0, 0}, releaseAt[NUM_IN] = {0, 0};
  bool holding[NUM_IN] = {false, false}, consumed[NUM_IN] = {false, false};
  bool paired[NUM_IN] = {false, false};  // Druck gehört schon zu einer Kombi

  void press(uint8_t i, uint32_t now) {
    pressAt[i] = now;
    holding[i] = false;
    consumed[i] = paired[i] = false;
    if (enabled[i]) edge(i, true);
    if (!enabled[i] || !taster[i] || consumed[i]) return;
    const uint8_t j = i ^ 1;
    // Auch wenn der erste Druck schon den Rollladen gestoppt hat, sonst führe er mit dem zweiten wieder los
    if (on[j] && enabled[j] && taster[j] && !paired[j] && !holding[j] && now - pressAt[j] <= KOMBI_WINDOW_MS) {
      paired[i] = paired[j] = true;
      consume(i);
      consume(j);
      kombi(0, 1);
    }
  }
  void release(uint8_t i, uint32_t now) {
    releaseAt[i] = now;
    if (enabled[i]) edge(i, false);
    if (holding[i]) {
      holding[i] = false;
      clicks[i] = 0;
      if (held) held(i, false);
      if (longRelease && !consumed[i]) gesture(i, "long");
    } else if (enabled[i] && taster[i] && !consumed[i]) {
      if (multi[i]) clicks[i]++;
      else gesture(i, "single");
    }
    consumed[i] = false;
  }
};

// ---------------------------------------------------------------- Zeiträume der Energiezähler
// Ein Tag ist als (Jahr % 100) * 366 + Tag im Jahr (ab 1) gespeichert, 0 = Uhrzeit unbekannt
enum : uint8_t { PER_DAY = 0, PER_WEEK, PER_MONTH, PER_YEAR, NUM_PER };
inline uint16_t dayNumber(int year, int yday) { return (uint16_t)((year % 100) * 366 + yday + 1); }

struct DayInfo {
  uint16_t year, week, month;  // week zählt durchgehend, Beginn Montag
};
inline DayInfo dayInfo(uint16_t no) {
  static const uint16_t START[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
  DayInfo d;
  d.year = (no - 1) / 366;
  const uint16_t yday = (no - 1) % 366, leap = d.year % 4 == 0;
  const uint32_t days = d.year * 365UL + (d.year + 3) / 4 + yday;  // seit 1.1.2000, einem Samstag
  d.week = (days + 5) / 7;
  d.month = 11;
  while (d.month && yday < START[d.month] + (d.month > 1 ? leap : 0)) d.month--;
  return d;
}

// Welche Zähler beginnen beim Wechsel von Tag a auf Tag b neu? Bit je Zeitraum.
// Springt die Uhr zurück, bleibt alles stehen
inline uint8_t periodsOver(uint16_t a, uint16_t b) {
  if (!a || !b || b <= a) return 0;
  const DayInfo x = dayInfo(a), y = dayInfo(b);
  uint8_t m = 1 << PER_DAY;
  if (x.week != y.week) m |= 1 << PER_WEEK;
  if (x.year != y.year || x.month != y.month) m |= 1 << PER_MONTH;
  if (x.year != y.year) m |= 1 << PER_YEAR;
  return m;
}
