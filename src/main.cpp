// xtreme house 2.5 - eigene Firmware für den Shelly 2.5 (ESP8266, zwei Relais, zwei Eingänge, ADE7953)
// Ausgänge wie beim 16-Kanal-Relais, Eingänge wie beim 16-Kanal-Eingang, dazu Rollladen mit Einmessung,
// Leistungsmessung und Schutz. Weboberfläche und Update kommen aus xtreme-house-core.

#include <Arduino.h>
#include <Wire.h>
#include <EEPROM.h>
#include <flash_hal.h>
#include <Schedule.h>
#include <StackThunk.h>
#include <time.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <host_name.h>
#include <Updater.h>
#include <ESPAsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "logic.h"
#include "wifi_join.h"
#include "ui.h"
#include <secure_io.h>
#include <web_auth.h>

// Startwerte für WLAN und MQTT nur im lokalen Build (env:local), nie in der verteilten Firmware
#ifdef USE_SECRETS
#include "secrets.h"
#else
#define WIFI1_SSID ""
#define WIFI1_PASS ""
#define WIFI2_SSID ""
#define WIFI2_PASS ""
#define MQTT_HOST ""
#define MQTT_USER ""
#define MQTT_PASS ""
#endif

#define FW_VERSION "0.1.14"
#define UPD_REPO "dr-apple/xtreme-house-2.5"
#define FW_USER_AGENT "xh25-firmware"
// Größerer Stapel für die Verschlüsselung, weil der Hardware-Timer für die Eingänge sie unterbricht
#define UPD_TLS_STACK 7200
#include <github_update.h>
#include <web_update.h>
#include <device_ip.h>
#include <device_button.h>
#include <clock_keep.h>
#include <wifi_rescue.h>
#include <wifi_scan.h>
#include <week_plan.h>
#include <Ticker.h>

static const char *MODEL = "2.5 Relais und Rollladen";
static const char *EXPORT_FORMAT = "xh25-config";
static const char *AP_SSID = "XH25-Setup";
static const uint32_t AP_AFTER_MS = 30000;  // ohne WLAN nach 30 s Setup-Netz öffnen
static const uint8_t NUM_CH = 2;

// ---------------------------------------------------------------- Anschlüsse des Shelly 2.5
static const uint8_t PIN_RELAY[NUM_CH] = {4, 15};
static const uint8_t PIN_INPUT[NUM_IN] = {13, 5};  // High = eingeschaltet
static const uint8_t PIN_SDA = 12, PIN_SCL = 14;
static const uint8_t PIN_LED = 0, PIN_BUTTON = 2;  // beide aktiv Low
static const uint8_t ADE_ADDR = 0x38;

// MQTT-Kennungen: Ausgänge xh25_<id>, Eingänge xh25_<id>_in. Für die xtreme-house-Integration sind das zwei
// Module, genau wie Relais- und Eingangsmodul
static String gBase, gIn;

// ---------------------------------------------------------------- Gewerke (Reihenfolge = gespeicherter Index)
struct Gewerk { const char *icon; const char *devclass; };
static const Gewerk GEW_OUT[] = {
    {"mdi:lightbulb", ""}, {"mdi:heat-wave", ""}, {"mdi:radiator", ""}, {"mdi:fan", ""},
    {"mdi:power-socket-de", "outlet"}, {"mdi:pump", ""}, {"mdi:window-shutter", "shutter"}, {"mdi:toggle-switch", ""},
    {"mdi:garage", "garage"}, {"mdi:valve", ""}, {"mdi:alarm-light", ""}, {"mdi:speaker", ""},
    {"mdi:speaker-wireless", ""}, {"mdi:doorbell", ""}, {"mdi:door-open", ""}, {"mdi:projector-screen", "shade"},
    {"mdi:timer-outline", ""},
};
static const uint8_t NUM_GEW = sizeof(GEW_OUT) / sizeof(GEW_OUT[0]);
static const uint8_t G_ROLLLADEN = 6, G_FREI = 7, G_VENTIL = 9, G_SUMMER = 13, G_TUER = 14, G_ZEIT = 16, G_DIMM = 16;

enum : uint8_t { TYPE_AUS = 0, TYPE_SCHALTER = 1, TYPE_ROLLLADEN = 2 };
// Eingänge wie beim 16-Kanal-Eingang: 2 = Rollladen mit 2 Tastern, 3 = Taster, 4 = Taster mehrfach, 5 = Rollladen mit 1 Taster
enum : uint8_t { IN_AUS = 0, IN_SCHALTER = 1, IN_ROLL2 = 2, IN_TASTER = 3, IN_MEHR = 4, IN_ROLL1 = 5 };
enum : uint8_t { CK_BEIDES = 0, CK_TIPPEN = 1, CK_HALTEN = 2, CK_HA = 3 };
enum : uint8_t { PON_AUS = 0, PON_EIN = 1, PON_LETZTER = 2 };

// ---------------------------------------------------------------- Einstellungen (EEPROM)
struct OutCfg {
  char name[25];
  char room[25];
  uint8_t type;
  uint8_t gewerk;
  uint32_t lz;  // Impuls- bzw. Abschaltzeit in ms (Summer, Zeitschalter)
};
struct InCfg {
  char name[25];
  char tname[25];
  char room[25];
  uint8_t type;
  uint8_t gewerk;
  uint8_t link;  // 1 = schaltet das eigene Relais direkt im Gerät
};
struct Settings {
  uint32_t magic;
  char gname[25];
  char groom[25];
  OutCfg out[NUM_CH];
  InCfg in[NUM_IN];
  uint32_t tOpen, tClose;
  uint8_t swap, calibrated, powerOn, longRelease;
  uint16_t holdMs;
  uint16_t maxPower;  // Watt je Kanal
  uint8_t maxTemp;    // °C
  uint8_t inSwap;     // Rollladen: 1 = Eingang 1 schließt, Eingang 2 öffnet. Lag bis 0.1.6 im Füllbereich (0)
  uint8_t coverKeys;  // Rollladen: Bedienung der Taster, CK_*. Lag bis 0.1.7 im Füllbereich (0)
};
struct NetCfg {
  uint32_t magic;
  char ssid1[33], pass1[65], ssid2[33], pass2[65];
  char mqttHost[65];
  uint16_t mqttPort;
  char mqttUser[33], mqttPass[65];
};
static const uint32_t SET_MAGIC = 0x58483235;  // "XH25"
static const uint32_t NET_MAGIC = 0x4E455431;  // "NET1"
static const int SET_OFF = 0, NET_OFF = 800, AUTH_OFF = 1300, PLAN_OFF = 1360, VENT_OFF = 1464, EEPROM_SIZE = 1536;
static_assert(sizeof(Settings) <= 800, "Einstellungen zu groß");
static_assert(sizeof(NetCfg) <= 500, "Netz-Einstellungen zu groß");
static_assert(AUTH_OFF + sizeof(XhWebAuth) <= PLAN_OFF && PLAN_OFF + sizeof(XhPlan) <= VENT_OFF, "Zeitplan passt nicht");

// Maximale Öffnungszeit der Ventile in Minuten
static const uint32_t VENT_MAGIC = 0x564E5431;  // "VNT1"
static const uint16_t VENT_MAX_MIN = 1440, VENT_DEFAULT_MIN = 30;
struct VentCfg {
  uint32_t magic;
  uint16_t min[NUM_CH];
};
static_assert(VENT_OFF + sizeof(VentCfg) <= EEPROM_SIZE, "Ventilzeiten passen nicht");
static VentCfg vent, ventNew;

static Settings cfg, cfgNew;
static bool cfgNewPending = false;
static NetCfg net;
static XhWebAuth auth;
static XhPlan plan, planNew;  // Zeitschaltuhr
static bool planNewPending = false, dirtyPlan = false;
static XhPlanClock planClock;
static const char TZ_LOCAL[] = "CET-1CEST,M3.5.0,M10.5.0/3";

static const uint32_t LZ_MIN_MS = 100, LZ_MAX_MS = 3600000UL;
static uint32_t clampU(long v, long lo, long hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void copyStr(char *dst, size_t n, const String &s) {
  memset(dst, 0, n);
  size_t len = min(s.length(), n - 1);
  while (len && ((uint8_t)s[len] & 0xC0) == 0x80) len--;  // Umlaute nicht zerschneiden
  memcpy(dst, s.c_str(), len);
}

static String cleanName(const String &in) {
  String o;
  for (size_t i = 0; i < in.length(); i++) {
    const char c = in[i];
    if (c == '"' || c == '\\' || (uint8_t)c < 32) continue;
    o += c;
  }
  o.trim();
  return o;
}

static void loadDefaults(Settings &s) {
  memset(&s, 0, sizeof(s));
  s.magic = SET_MAGIC;
  for (uint8_t i = 0; i < NUM_CH; i++) {
    snprintf(s.out[i].name, sizeof(s.out[i].name), "Relais %u", i + 1);
    s.out[i].type = TYPE_SCHALTER;
    s.out[i].gewerk = G_FREI;
    s.out[i].lz = 5000;
  }
  for (uint8_t i = 0; i < NUM_IN; i++) {
    snprintf(s.in[i].name, sizeof(s.in[i].name), "Eingang %u", i + 1);
    s.in[i].type = IN_SCHALTER;
    s.in[i].gewerk = G_FREI;
    s.in[i].link = 1;
  }
  s.tOpen = s.tClose = 20000;
  s.powerOn = PON_LETZTER;
  s.holdMs = 800;
  s.maxPower = 2000;
  s.maxTemp = 80;
}

// Alle Werte in gültige Grenzen bringen (Import, alte Stände)
static void sanitize(Settings &s) {
  s.gname[24] = s.groom[24] = 0;
  for (uint8_t i = 0; i < NUM_CH; i++) {
    OutCfg &o = s.out[i];
    o.name[24] = o.room[24] = 0;
    if (!o.name[0]) snprintf(o.name, sizeof(o.name), "Relais %u", i + 1);
    if (o.type > TYPE_ROLLLADEN || (i > 0 && o.type == TYPE_ROLLLADEN)) o.type = TYPE_SCHALTER;
    if (o.gewerk >= NUM_GEW) o.gewerk = G_FREI;
    o.lz = clampU(o.lz, LZ_MIN_MS, LZ_MAX_MS);
  }
  // Ohne eigenen Namen heißt der Kanal nach der Betriebsart
  if (s.out[0].type == TYPE_ROLLLADEN && !strcmp(s.out[0].name, "Relais 1")) strcpy(s.out[0].name, "Rollladen");
  else if (s.out[0].type != TYPE_ROLLLADEN && !strcmp(s.out[0].name, "Rollladen")) strcpy(s.out[0].name, "Relais 1");
  for (uint8_t i = 0; i < NUM_IN; i++) {
    InCfg &n = s.in[i];
    n.name[24] = n.tname[24] = n.room[24] = 0;
    if (!n.name[0]) snprintf(n.name, sizeof(n.name), "Eingang %u", i + 1);
    if (n.type > IN_ROLL1 || (i > 0 && n.type == IN_ROLL2)) n.type = IN_TASTER;
    if (n.gewerk >= NUM_GEW) n.gewerk = G_FREI;
    n.link = n.link ? 1 : 0;
  }
  s.tOpen = clampU(s.tOpen, 1000, LZ_MAX_MS);
  s.tClose = clampU(s.tClose, 1000, LZ_MAX_MS);
  s.swap = s.swap ? 1 : 0;
  s.inSwap = s.inSwap == 1 ? 1 : 0;
  if (s.coverKeys > CK_HA) s.coverKeys = CK_BEIDES;
  s.calibrated = s.calibrated ? 1 : 0;
  s.longRelease = s.longRelease ? 1 : 0;
  if (s.powerOn > PON_LETZTER) s.powerOn = PON_LETZTER;
  s.holdMs = clampU(s.holdMs, 100, 5000);
  s.maxPower = clampU(s.maxPower, 50, 2300);
  s.maxTemp = clampU(s.maxTemp, 50, 90);
}

static void saveSettings() {
  EEPROM.put(SET_OFF, cfg);
  EEPROM.commit();
}
static void saveVent() {
  EEPROM.put(VENT_OFF, vent);
  EEPROM.commit();
}
static void saveNet() {
  net.magic = NET_MAGIC;
  EEPROM.put(NET_OFF, net);
  EEPROM.commit();
}

static void loadAll() {
  EEPROM.get(SET_OFF, cfg);
  if (cfg.magic != SET_MAGIC) loadDefaults(cfg);
  sanitize(cfg);
  EEPROM.get(NET_OFF, net);
  if (net.magic != NET_MAGIC) {
    memset(&net, 0, sizeof(net));
    copyStr(net.ssid1, sizeof(net.ssid1), WIFI1_SSID);
    copyStr(net.pass1, sizeof(net.pass1), WIFI1_PASS);
    copyStr(net.ssid2, sizeof(net.ssid2), WIFI2_SSID);
    copyStr(net.pass2, sizeof(net.pass2), WIFI2_PASS);
    copyStr(net.mqttHost, sizeof(net.mqttHost), MQTT_HOST);
    copyStr(net.mqttUser, sizeof(net.mqttUser), MQTT_USER);
    copyStr(net.mqttPass, sizeof(net.mqttPass), MQTT_PASS);
    net.mqttPort = 1883;
#ifdef USE_SECRETS
    saveNet();  // gleich merken, damit danach die verteilte Firmware ohne Startwerte läuft
#endif
  }
  if (!net.mqttPort) net.mqttPort = 1883;
  EEPROM.get(AUTH_OFF, auth);
  if (auth.enabled != 1) auth.enabled = 0;  // frisches EEPROM ist 0xFF
  EEPROM.get(PLAN_OFF, plan);
  xhPlanCheck(plan, NUM_CH);
  EEPROM.get(VENT_OFF, vent);
  const bool ventOk = vent.magic == VENT_MAGIC;
  vent.magic = VENT_MAGIC;
  for (uint8_t i = 0; i < NUM_CH; i++)
    if (!ventOk || vent.min[i] < 1 || vent.min[i] > VENT_MAX_MIN) vent.min[i] = VENT_DEFAULT_MIN;
}

// ---------------------------------------------------------------- Zustand
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
AsyncWebServer server(80);

static bool apOn = false;
static uint32_t wifiLostSince = 0;
static bool restartPending = false;
static uint32_t restartAt = 0;
static bool factoryPending = false;

static bool outOn[NUM_CH];
static uint32_t timedUntil[NUM_CH];
static bool dirtyOut[NUM_CH], dirtyIn[NUM_IN], dirtySet = false;
static bool logDirty = false;  // Relais oder Position haben sich geändert: merken
static uint8_t pubStep = 0;    // nächster Schritt der Discovery, 0 = fertig

static Cover cover;
static Keys keys;

static bool coverMode() { return cfg.out[0].type == TYPE_ROLLLADEN; }
static bool isSwitchLike(uint8_t i) { return !coverMode() && cfg.out[i].type == TYPE_SCHALTER; }
static bool isTimed(uint8_t i) {
  return isSwitchLike(i) && (cfg.out[i].gewerk == G_SUMMER || cfg.out[i].gewerk == G_ZEIT);
}
static bool isValve(uint8_t i) { return isSwitchLike(i) && cfg.out[i].gewerk == G_VENTIL; }
// Als Rollladen sind die Eingänge fest vorgegeben: Kanal 1 öffnet, Kanal 2 schließt. Die Einstellungen für 2 Relais bleiben erhalten
static uint8_t inType(uint8_t i) { return coverMode() ? (i ? IN_TASTER : IN_ROLL2) : cfg.in[i].type; }
static uint8_t inGewerk(uint8_t i) { return coverMode() ? G_ROLLLADEN : cfg.in[i].gewerk; }
static bool inOcc(uint8_t i) { return i == 1 && inType(0) == IN_ROLL2; }
static bool inEnabled(uint8_t i) { return inOcc(i) || inType(i) != IN_AUS; }
static bool inTaster(uint8_t i) { return inOcc(i) || inType(i) >= IN_ROLL2; }
static bool inMulti(uint8_t i) {
  if (coverMode()) return true;  // Öffnen und Schließen kennen beide alle Gesten
  if (inOcc(i)) return false;
  const uint8_t t = inType(i), g = inGewerk(i);
  return t == IN_ROLL2 || t == IN_MEHR || t == IN_ROLL1 ||
         (t == IN_TASTER && (g == G_DIMM || g == G_ROLLLADEN));
}
static bool inLink(uint8_t i) { return cfg.in[inOcc(i) ? 0 : i].link; }
// Nur halten: fährt ab dem Drücken bis zum Loslassen, ohne Gesten
static bool coverHold() { return coverMode() && inLink(0) && cfg.coverKeys == CK_HALTEN; }

// ---------------------------------------------------------------- Schutz und Relais
enum : uint8_t { PROT_OK = 0, PROT_LOAD = 1, PROT_HOT = 2 };
static uint8_t prot = PROT_OK;

static uint32_t valveSince[NUM_CH];
static bool valveOpen[NUM_CH];  // Öffnung wird überwacht

static void relayRaw(uint8_t i, bool on) {
  if (outOn[i] == on) return;
  valveOpen[i] = on && isValve(i);
  valveSince[i] = millis();
  digitalWrite(PIN_RELAY[i], on ? HIGH : LOW);
  outOn[i] = on;
  dirtyOut[i] = true;
}

// Ventile schließen spätestens nach der maximalen Öffnungszeit. Läuft über einen Ticker und nicht über loop(): ein
// hängender MQTT-Server hält loop() mehrere Sekunden auf, das Ventil muss trotzdem pünktlich schließen. Die Zeit zählt
// ab dem Öffnen, ein weiteres "Auf" verlängert sie nicht. Uhrzeit, WLAN und Home Assistant werden nicht gebraucht.
static Ticker valveTicker;
static uint32_t valveLimitMs(uint8_t i) { return vent.min[i] * 60000UL; }
static void valveGuard() {
  for (uint8_t i = 0; i < NUM_CH; i++) {
    if (!outOn[i] || !isValve(i)) continue;
    if (!valveOpen[i]) {  // Gewerk bei eingeschaltetem Ausgang auf Ventil gestellt
      valveOpen[i] = true;
      valveSince[i] = millis();
    } else if (millis() - valveSince[i] >= valveLimitMs(i)) {
      relayRaw(i, false);
      logDirty = true;
    }
  }
}

static void coverRelays(bool r1, bool r2) {
  if (!r1) relayRaw(0, false);
  if (!r2) relayRaw(1, false);
  if (r1 && !r2) relayRaw(0, true);
  if (r2 && !r1) relayRaw(1, true);
}

// Darf eingeschaltet werden? Nach Überlast hebt ein neuer Befehl die Sperre auf, bei Übertemperatur erst die Abkühlung
static bool mayTurnOn() {
  if (prot == PROT_HOT) return false;
  if (prot == PROT_LOAD) {
    prot = PROT_OK;
    dirtySet = true;
  }
  return true;
}

static void allOff() {
  cover.stop(millis());
  for (uint8_t i = 0; i < NUM_CH; i++) {
    timedUntil[i] = 0;
    relayRaw(i, false);
  }
  logDirty = true;
}

static void switchCmd(uint8_t i, bool on) {
  if (i >= NUM_CH || !isSwitchLike(i)) return;
  dirtyOut[i] = true;
  if (on && !mayTurnOn()) return;
  relayRaw(i, on);
  timedUntil[i] = on && isTimed(i) ? (millis() + cfg.out[i].lz) | 1 : 0;
  logDirty = true;
}

static void coverGo(float target) {
  if (!coverMode() || !mayTurnOn()) return;
  cover.go(millis(), target);
  logDirty = true;
}
static void coverStop() {
  if (!coverMode()) return;
  cover.stop(millis());
  logDirty = true;
}

// ---------------------------------------------------------------- Messchip ADE7953
struct Meter {
  bool ok = false;
  float v = 0, p[NUM_CH] = {0, 0}, a[NUM_CH] = {0, 0};
  float temp = NAN;
};
static Meter meter;
static double eTotal[NUM_CH], ePer[NUM_PER][NUM_CH];  // Wh, ePer: heute, Woche, Monat, Jahr
static uint16_t eDayNo = 0;                           // Tag, zu dem ePer gehört
static float pubP[NUM_CH] = {-99, -99};
static uint32_t measPubAt = 0;

static bool adeWrite(uint16_t reg, uint32_t v, uint8_t n) {
  Wire.beginTransmission(ADE_ADDR);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  while (n--) Wire.write((uint8_t)(v >> (8 * n)));
  return Wire.endTransmission() == 0;
}
static bool adeRead(uint16_t reg, uint32_t &v, uint8_t n) {
  Wire.beginTransmission(ADE_ADDR);
  Wire.write(reg >> 8);
  Wire.write(reg & 0xFF);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(ADE_ADDR, n) != n) return false;
  v = 0;
  while (n--) v = (v << 8) | Wire.read();
  return true;
}
static bool adeInit() {
  uint32_t c = 0;
  if (!adeRead(0x102, c, 2)) return false;
  bool good = adeWrite(0x102, c & 0x7FFF, 2);  // Schnittstelle auf I2C festlegen
  good &= adeWrite(0x0FE, 0xAD, 1);            // empfohlene Einstellung laut Datenblatt
  good &= adeWrite(0x120, 0x0030, 2);
  for (uint16_t r : {0x007, 0x008, 0x009}) good &= adeWrite(r, 0, 1);  // Verstärkung 1
  for (uint16_t r : {0x380, 0x381, 0x382, 0x38C, 0x38D, 0x38E}) good &= adeWrite(r, 0x400000, 4);
  return good;
}

#ifdef XH25_SIM
static float simLoad[NUM_CH] = {0, 0}, simTemp = 0, simPos = 40, simUp = 12, simDown = 11;
static String simLog;
static bool simMotor = false, simNoMeter = false;
static void simTick(uint32_t dt) {
  if (!simMotor) return;
  const bool a = outOn[0], b = outOn[1];
  simPos += (a ? 100.0f / simUp : 0) * dt / 1000 - (b ? 100.0f / simDown : 0) * dt / 1000;
  simPos = constrain(simPos, 0, 100);
  simLoad[0] = a && simPos < 100 ? 130 : 0;
  simLoad[1] = b && simPos > 0 ? 120 : 0;
}
#endif

static uint16_t today() {
  const time_t t = time(nullptr);
  if (t < 1700000000) return 0;  // Uhrzeit noch nicht bekannt
  const struct tm *l = localtime(&t);
  return dayNumber(l->tm_year, l->tm_yday);
}

// Alle 500 ms: messen, Energie zählen, Überlast abschalten
static void measureTick() {
  static uint32_t last = 0, initAt = 0, tempAt = 0;
  static uint8_t errs = 0;
  const uint32_t now = millis();
  if (now - last < 500) return;
  const uint32_t dt = now - last;
  last = now;
  if (!meter.ok && (!initAt || now - initAt > 5000)) {
    initAt = now | 1;
    meter.ok = adeInit();
    errs = 0;
    return;
  }
  if (meter.ok) {
    uint32_t v = 0, pa = 0, pb = 0, ia = 0, ib = 0;
    // Beim Shelly 2.5 sind die Messkanäle vertauscht: Kanal 1 = B, Kanal 2 = A
    const bool good = adeRead(0x31C, v, 4) && adeRead(0x312, pa, 4) && adeRead(0x313, pb, 4) && adeRead(0x31A, ia, 4) &&
                      adeRead(0x31B, ib, 4);
    if (good) {
      errs = 0;
      meter.v = v / 26000.0f;
      meter.p[0] = fabsf((int32_t)pb / 154.0f);
      meter.p[1] = fabsf((int32_t)pa / 154.0f);
      meter.a[0] = ib / 100000.0f;
      meter.a[1] = ia / 100000.0f;
    } else if (++errs >= 3) {
      meter.ok = false;
      dirtySet = true;
    }
#ifdef XH25_SIM
    simTick(dt);
    for (uint8_t i = 0; i < NUM_CH; i++)
      if (simLoad[i] > 0) {
        meter.p[i] = outOn[i] ? simLoad[i] : 0;
        meter.a[i] = meter.p[i] / 230;
      }
    if (simNoMeter) meter.ok = false;
#endif
    for (uint8_t i = 0; i < NUM_CH && good; i++) {
      // Grundrauschen des Messchips bei offenem Relais nicht zählen
      if (!outOn[i] && meter.p[i] < 2) meter.p[i] = meter.a[i] = 0;
      const double wh = (double)meter.p[i] * dt / 3600000.0;
      eTotal[i] += wh;
      for (uint8_t k = 0; k < NUM_PER; k++) ePer[k][i] += wh;
      if (meter.p[i] > cfg.maxPower && outOn[i] && prot == PROT_OK) {
        allOff();
        prot = PROT_LOAD;
        dirtySet = true;
      }
    }
  }
  if (!tempAt || now - tempAt > 5000) {
    tempAt = now | 1;
    // NTC (10 kOhm, B 3350) gegen Masse, 32 kOhm an 3,3 V
    const float u = analogRead(A0) / 1024.0f;
    float t = NAN;
    if (u > 0.02f && u < 0.98f) {
      const float r = 32000.0f * u / (3.3f - u);
      t = 1.0f / (1.0f / 298.15f + logf(r / 10000.0f) / 3350.0f) - 273.15f;
    }
#ifdef XH25_SIM
    if (simTemp > 0) t = simTemp;
#endif
    meter.temp = t;
    if (!isnan(t) && t > cfg.maxTemp && prot != PROT_HOT) {
      allOff();
      prot = PROT_HOT;
      dirtySet = true;
    } else if (prot == PROT_HOT && t < cfg.maxTemp - 10) {
      prot = PROT_OK;
      dirtySet = true;
    }
    const uint16_t d = today();
    if (d && d != eDayNo) {
      const uint8_t over = periodsOver(eDayNo, d);
      for (uint8_t k = 0; k < NUM_PER; k++)
        if ((over >> k) & 1) ePer[k][0] = ePer[k][1] = 0;
      eDayNo = d;
      logDirty = true;
    }
  }
}

// ---------------------------------------------------------------- Protokoll im Flash
// Position, Relaiszustand und Energiezähler in zwei eigenen Sektoren am Anfang des ungenutzten Dateisystem-Bereichs.
// Verteilt die Schreibzugriffe und gefährdet bei Stromausfall nicht die Einstellungen. Während einer Fahrt steht
// "unbekannt" darin, damit nach einem Stromausfall keine falsche Position geladen wird
struct Rec {
  uint32_t magic, seq;
  uint8_t pos, relays;
  uint16_t day;
  float tot[NUM_CH], per[NUM_PER][NUM_CH];
  uint32_t layout;  // zuletzt an Home Assistant gemeldete Geräteaufteilung, 0 = noch keine (bis 0.1.3)
  uint32_t spare;
  uint32_t check;
};
static_assert(sizeof(Rec) == 64, "Rec muss 64 Byte haben");
static const uint32_t REC_MAGIC = 0x52454333;  // "REC3"
// Format bis 0.1.2, wird beim ersten Start übernommen
struct RecOld {
  uint32_t magic, seq;
  uint8_t pos, relays;
  uint16_t day;
  float tot[NUM_CH], dayWh[NUM_CH];
  uint32_t check;
};
static_assert(sizeof(RecOld) == 32, "RecOld muss 32 Byte haben");
static const uint32_t REC_MAGIC_OLD = 0x52454332;  // "REC2"
static const uint8_t POS_UNKNOWN = 255;
static const uint32_t SECTOR = 4096;
static const uint16_t PER_SECTOR = SECTOR / sizeof(Rec), SLOTS = 2 * PER_SECTOR;
static uint32_t recSeq = 0;
static uint16_t recNext = 0;
static Rec recLast;
static bool recMigrate = false;
static uint32_t haLayout = 0;  // siehe Rec::layout

static uint32_t recAddr(uint16_t slot) { return FS_PHYS_ADDR + (uint32_t)slot * sizeof(Rec); }
template <typename T>
static uint32_t recCheck(const T &r) {
  uint32_t h = 2166136261u;  // FNV-1a
  const uint8_t *b = (const uint8_t *)&r;
  for (size_t k = 0; k < sizeof(T) - 4; k++) h = (h ^ b[k]) * 16777619u;
  return h;
}
static bool recRead(uint16_t slot, Rec &r) { return ESP.flashRead(recAddr(slot), (uint32_t *)&r, sizeof(r)); }

static void loadOldLog() {
  RecOld o;
  for (uint16_t s = 0; s < 2 * SECTOR / sizeof(o); s++) {
    if (!ESP.flashRead(FS_PHYS_ADDR + (uint32_t)s * sizeof(o), (uint32_t *)&o, sizeof(o)) || o.magic != REC_MAGIC_OLD ||
        o.check != recCheck(o) || o.seq <= recSeq)
      continue;
    recSeq = o.seq;
    recNext = s < SECTOR / sizeof(o) ? PER_SECTOR : 0;  // im anderen Sektor beginnen, der alte Stand bleibt solange erhalten
    recLast.pos = o.pos;
    recLast.relays = o.relays;
    recLast.day = o.day;
    for (uint8_t i = 0; i < NUM_CH; i++) {
      recLast.tot[i] = o.tot[i];
      for (uint8_t k = 0; k < NUM_PER; k++) recLast.per[k][i] = o.dayWh[i];  // der heutige Tag zählt überall mit
    }
  }
  if (recSeq) logDirty = recMigrate = true;
}

static void loadLog() {
  memset(&recLast, 0, sizeof(recLast));
  recLast.pos = POS_UNKNOWN;
  Rec r;
  for (uint16_t s = 0; s < SLOTS; s++) {
    if (!recRead(s, r) || r.magic != REC_MAGIC || r.check != recCheck(r) || r.seq <= recSeq) continue;
    recSeq = r.seq;
    recNext = (s + 1) % SLOTS;
    recLast = r;
  }
  if (!recSeq) loadOldLog();
  if (recLast.pos <= 100) cover.pos = recLast.pos;
  eDayNo = recLast.day;
  haLayout = recLast.layout;
  for (uint8_t i = 0; i < NUM_CH; i++) {
    eTotal[i] = recLast.tot[i];
    for (uint8_t k = 0; k < NUM_PER; k++) ePer[k][i] = recLast.per[k][i];
  }
}

// Nur aus loop() aufrufen
static void saveLog(bool force = false) {
  static uint32_t energyAt = 0;
  bool energy = force;
  if (millis() - energyAt > 600000UL) {
    energyAt = millis();
    energy = true;
  }
  if (!logDirty && !energy) return;
  logDirty = false;
  Rec r;
  memset(&r, 0, sizeof(r));
  r.pos = (coverMode() && !cover.moving() && !cover.calibrating() && cover.pos >= 0) ? (uint8_t)(cover.pos + 0.5f) : POS_UNKNOWN;
  if (!coverMode()) r.relays = (outOn[0] ? 1 : 0) | (outOn[1] ? 2 : 0);
  r.day = eDayNo;
  r.layout = haLayout;
  bool moved = false;
  for (uint8_t i = 0; i < NUM_CH; i++) {
    r.tot[i] = eTotal[i];
    for (uint8_t k = 0; k < NUM_PER; k++) r.per[k][i] = ePer[k][i];
    moved |= fabsf(r.tot[i] - recLast.tot[i]) >= 0.5f;
  }
  if (r.pos == recLast.pos && r.relays == recLast.relays && r.day == recLast.day && r.layout == recLast.layout && !moved &&
      !recMigrate) return;
  recMigrate = false;
  r.magic = REC_MAGIC;
  r.seq = ++recSeq;
  r.check = recCheck(r);
  recLast = r;
  // Ein abgebrochener Platz ist unbrauchbar, dann den nächsten nehmen. Gelöscht wird nur der ältere Sektor
  for (uint8_t attempt = 0; attempt < 4; attempt++) {
    const uint16_t s = recNext;
    recNext = (recNext + 1) % SLOTS;
    if (s % PER_SECTOR == 0 && !ESP.flashEraseSector(recAddr(s) / SECTOR)) continue;
    Rec back;
    if (!ESP.flashWrite(recAddr(s), (uint32_t *)&r, sizeof(r))) continue;
    if (recRead(s, back) && !memcmp(&back, &r, sizeof(r))) return;
  }
}

// Fünfmal kurz Strom aus und ein: WLAN vergessen, danach öffnet das Gerät sein Setup-Netz.
// Eigener Sektor, jeder Start hängt ein Wort an. So kann das ständige Ausschalten keine Einstellungen beschädigen
static const uint32_t BOOT_ADDR = FS_PHYS_ADDR + 2 * SECTOR;
static const uint32_t BOOT_MARK = 0x424F4F54, BOOT_OK = 0;
static uint32_t bootSlot = 0;
static uint8_t bootCount() {
  uint32_t w = 0;
  uint8_t n = 0;
  for (bootSlot = 0; bootSlot < SECTOR / 4; bootSlot++) {
    if (!ESP.flashRead(BOOT_ADDR + bootSlot * 4, &w, 4) || w == 0xFFFFFFFF) break;
    n = w == BOOT_MARK ? n + 1 : 0;
  }
  const uint32_t reason = ESP.getResetInfoPtr()->reason;
  if (reason != REASON_DEFAULT_RST && reason != REASON_EXT_SYS_RST) return 0;
  if (bootSlot >= SECTOR / 4) {
    ESP.flashEraseSector(BOOT_ADDR / SECTOR);
    bootSlot = 0;
  }
  w = BOOT_MARK;
  ESP.flashWrite(BOOT_ADDR + bootSlot * 4, &w, 4);
  return n + 1;
}
// Läuft das Gerät 10 s, zählt der Start nicht mehr
static void bootDone() {
  static bool done = false;
  if (done || millis() < 10000) return;
  done = true;
  uint32_t w = BOOT_OK;
  if (bootSlot < SECTOR / 4) ESP.flashWrite(BOOT_ADDR + bootSlot * 4, &w, 4);
}

// ---------------------------------------------------------------- Ereignisse an Home Assistant
// Erst merken, loop() sendet sie: Tasten werden auch während der Update-Prüfung ausgewertet, dort ist MQTT nicht erlaubt
struct Ev { uint8_t ch; const char *ev; };
static const uint8_t EV_MAX = 16;
static Ev evq[EV_MAX];
static uint8_t evHead = 0, evCnt = 0;
static uint32_t lastInputAt = 0;

static void queueEvent(uint8_t ch, const char *ev) {
  if (evCnt >= EV_MAX) return;
  evq[(evHead + evCnt++) % EV_MAX] = {ch, ev};
}

// ---------------------------------------------------------------- Eingänge: was ein Druck auslöst
static void coverToggle() {
  if (cover.moving() || cover.calibrating()) coverStop();
  else coverGo(cover.pos > 50 ? 0 : 100);
}

static void onEdge(uint8_t i, bool active) {
  lastInputAt = millis();
  dirtyIn[i] = true;
  if (!inLink(i)) return;
  if (cover.calibrating() && active) {  // jeder Druck bricht die Einmessung ab
    allOff();
    keys.consume(i);
    return;
  }
  if (coverHold()) {
    if (active && !keys.on[i ^ 1]) coverGo(i == 0 ? 100 : 0);
    else coverStop();
    return;
  }
  if (coverMode()) {
    if (active && cover.moving()) {  // jeder Druck während der Fahrt stoppt sofort
      coverStop();
      keys.consume(i);
    }
  } else if (!inTaster(i)) {
    switchCmd(i, !outOn[i]);  // Schalter: jede Änderung schaltet um
  } else if (active && !inMulti(i)) {
    switchCmd(i, !outOn[i]);
  }
}

static void onGesture(uint8_t i, const char *ev) {
  if (!inLink(i)) {
    queueEvent(i, ev);
    return;
  }
  if (!inMulti(i) || coverHold()) return;  // schon beim Drücken erledigt
  if (coverMode()) {
    // Gleiche Bedienung wie in der xtreme-house-Integration: doppelt halb, dreifach 10-%-Schritt, lang fahren
    if (!strcmp(ev, "single")) {
      coverGo(i == 0 ? 100 : 0);
    } else if (cfg.coverKeys == CK_HA && strcmp(ev, "long")) {
      queueEvent(i, ev);  // doppelt und dreifach bleiben frei für Home Assistant
    } else if (!strcmp(ev, "double")) {
      coverGo(50);
    } else if (!strcmp(ev, "triple") && cover.pos >= 0) {
      coverGo(cover.pos >= 50 ? cover.pos - 10 : cover.pos + 10);
    }
    return;
  }
  if (!strcmp(ev, "single")) switchCmd(i, !outOn[i]);
  else queueEvent(i, ev);  // die übrigen Gesten bleiben frei für Home Assistant
}

static void onHeld(uint8_t i, bool start) {
  if (!inLink(i) || !coverMode()) return;
  if (!start) {
    if (cfg.coverKeys != CK_TIPPEN) coverStop();
  } else coverGo(i == 0 ? 100 : 0);
}

static void onKombi(uint8_t, uint8_t) {
  if (coverMode() && inLink(0)) {
    coverStop();
    return;
  }
  if (!inLink(0) || !inLink(1) || (inMulti(0) && inMulti(1))) queueEvent(0, "kombi");
}

static void swapKeys(bool v, uint8_t mode);

static void applyKeys() {
  swapKeys(coverMode() && cfg.inSwap, cfg.coverKeys);
  for (uint8_t i = 0; i < NUM_IN; i++) {
    keys.enabled[i] = inEnabled(i);
    keys.taster[i] = inTaster(i);
    keys.multi[i] = inMulti(i) && !coverHold();
  }
  keys.holdMs = cfg.holdMs;
  keys.longRelease = cfg.longRelease;
}

// ---------------------------------------------------------------- Eingänge abtasten (Verfahren vom 16-Kanal-Eingang)
static bool simSet[NUM_IN], simVal[NUM_IN];  // Testeingabe über /api/input
static volatile bool inSwapped = false;      // Eingang 1 und 2 getauscht
struct TestPulse { uint32_t start; uint16_t on, off; uint8_t ch, n; };
static volatile TestPulse pulse;

static uint8_t IRAM_ATTR readInputs(uint32_t now) {
  const uint32_t g = GPI;
  uint8_t in = ((g >> 13) & 1) | (((g >> 5) & 1) << 1);
  for (uint8_t i = 0; i < NUM_IN; i++)
    if (simSet[i]) in = simVal[i] ? (in | (1 << i)) : (in & ~(1 << i));
  if (pulse.n && (int32_t)(now - pulse.start) >= 0) {
    uint32_t t = now - pulse.start;
    uint8_t k = 0;
    while (k < pulse.n && t >= (uint32_t)pulse.on + pulse.off) {
      t -= (uint32_t)pulse.on + pulse.off;
      k++;
    }
    if (k >= pulse.n) pulse.n = 0;
    else if (t < pulse.on) in |= 1 << pulse.ch;
  }
  if (inSwapped) in = ((in & 1) << 1) | (in >> 1);  // danach ist Kanal 1 immer Öffnen
  return in;
}

// Merkliste der Abtastungen, zwei Hälften: der Timer schreibt in eine, ausgewertet wird die andere
struct Sample { uint32_t first, last; uint16_t in, n; };
static const uint8_t SAMPLES = 32;
static Sample samples[2][SAMPLES];
static volatile uint8_t sampleCnt = 0, sampleBuf = 0;

static void IRAM_ATTR addSample(uint16_t in, uint32_t now) {
  Sample *s = samples[sampleBuf];
  const uint8_t c = sampleCnt;
  if (c && s[c - 1].in == in && s[c - 1].n < 0xFFFF) {
    s[c - 1].last = now;
    s[c - 1].n++;
  } else if (c < SAMPLES) {
    s[c].first = s[c].last = now;
    s[c].in = in;
    s[c].n = 1;
    sampleCnt = c + 1;
  }
}

// Taster tauschen oder anders bedienen: ein gerade gedrückter Taster löst dabei nichts aus. Eine laufende Fahrt stoppt, weil sein Loslassen sonst fehlen würde
static void swapKeys(bool v, uint8_t mode) {
  static uint8_t modeNow = CK_BEIDES;
  if (v == inSwapped && mode == modeNow) return;
  modeNow = mode;
  if (cover.moving() || cover.calibrating()) allOff();
  noInterrupts();
  inSwapped = v;
  sampleCnt = 0;
  interrupts();
  keys.init(readInputs(millis()));
  for (uint8_t i = 0; i < NUM_IN; i++) dirtyIn[i] = true;
}

static void evalSamples() {
  if (!sampleCnt) return;
  noInterrupts();
  const uint8_t buf = sampleBuf, cnt = sampleCnt;
  sampleBuf = buf ^ 1;
  sampleCnt = 0;
  interrupts();
  for (uint8_t k = 0; k < cnt; k++) {
    const Sample &s = samples[buf][k];
    for (uint16_t j = 0; j < s.n; j++)
      keys.step(s.in, s.n < 2 ? s.first : s.first + (uint32_t)((uint64_t)(s.last - s.first) * j / (s.n - 1)));
  }
}

// Die Verschlüsselung der Update-Prüfung rechnet bis zu 0,7 s ohne Pause, solange liest ein Hardware-Timer
static volatile bool isrOn = false;
static void IRAM_ATTR scanIsr() {
  const uint32_t now = millis();
  addSample(readInputs(now), now);
}
static void isrStart() {
  isrOn = true;
  timer1_attachInterrupt(scanIsr);
  timer1_enable(TIM_DIV16, TIM_EDGE, TIM_LOOP);
  timer1_write(50000);  // 10 ms
}
static void isrStop() {
  timer1_disable();
  timer1_detachInterrupt();
  isrOn = false;
}

static void scanInputs() {
  static uint32_t lastScan = 0;
  if (isrOn) isrStop();
  const uint32_t now = millis();
  if (now - lastScan >= 10) {
    lastScan = now;
    addSample(readInputs(now), now);
  }
  evalSamples();
}

// fn auf einem anderen Stapel ausführen
extern "C" void callOnStack(void (*fn)(), uint32_t sp);
__asm__(
    ".section .irom0.text\n"
    ".align 4\n"
    ".global callOnStack\n"
    ".type callOnStack, @function\n"
    "callOnStack:\n"
    "  addi a1, a1, -16\n"
    "  s32i a0, a1, 0\n"
    "  s32i a12, a1, 4\n"
    "  mov a12, a1\n"
    "  mov a1, a3\n"
    "  callx0 a2\n"
    "  mov a1, a12\n"
    "  l32i a12, a1, 4\n"
    "  l32i a0, a1, 0\n"
    "  addi a1, a1, 16\n"
    "  ret\n"
    ".size callOnStack, . - callOnStack\n"
    ".text\n");

static uint32_t checkInputAt = 0;
static void evalWhileChecking() {
  evalSamples();
  if (lastInputAt != checkInputAt || cover.moving()) updAbort();
}

static void buttonTick();
static uint32_t loopAt = 0;  // Beginn des letzten loop()-Durchlaufs

static void coverTick() {
  if (coverMode()) cover.tick(millis(), meter.p[0] + meter.p[1], meter.ok);
}

// Läuft bei jedem yield(), wenn loop() gerade wartet (WLAN-Suche, Broker nicht erreichbar, Update-Prüfung):
// Tasten, Rollladen und Überlastschutz bleiben aktiv
static bool whileWaiting() {
  if (updState != "checking") {
    if (millis() - loopAt < 20) return true;
    scanInputs();
    buttonTick();
    measureTick();
    coverTick();
    return true;
  }
  if (stack_thunk_get_refcnt()) {
    const uint32_t sp = (uint32_t)__builtin_frame_address(0);
    if (sp >= (uint32_t)stack_thunk_ptr && sp <= (uint32_t)stack_thunk_top) {
      if (isrOn) callOnStack(evalWhileChecking, ((uint32_t)stack_thunk_save - 32) & ~15UL);
      return true;
    }
  }
  if (!isrOn) {
    checkInputAt = lastInputAt;
    isrStart();
  }
  evalWhileChecking();
  measureTick();
  coverTick();
  return true;
}

// ---------------------------------------------------------------- MQTT-Ausgabe
static String availTopic() { return gBase + "/availability"; }
static String two(const char *kind, uint8_t i) { return String(kind) + "0" + String(i + 1); }

static void pub(const String &topic, const String &payload, bool retain = true) {
  if (topic.startsWith("homeassistant/") && topic.endsWith("/config") && payload.startsWith("{")) {
    const String p = "{\"availability_topic\":\"" + availTopic() + "\"," + payload.substring(1);
    if (!mqtt.publish(topic.c_str(), p.c_str(), retain)) Serial.printf("MQTT zu lang: %s (%u)\n", topic.c_str(), p.length());
    return;
  }
  mqtt.publish(topic.c_str(), payload.c_str(), retain);
}

static const char *CAL_TEXT[] = {"bereit", "1/3 fährt nach unten", "2/3 misst nach oben", "3/3 misst nach unten", "fertig",
                                 "abgebrochen", "Fehler: Messchip antwortet nicht", "Fehler: kein Motor erkannt",
                                 "Fehler: kein Endanschlag erkannt", "gesperrt"};
static String calText() {
  if (cover.cal == CAL_DONE) return "fertig: hoch " + String(cover.calUp, 1) + " s, runter " + String(cover.calDown, 1) + " s";
  return CAL_TEXT[cover.cal];
}
static const char *statusText() {
  if (prot == PROT_HOT) return "Übertemperatur: alles aus";
  if (prot == PROT_LOAD) return "Überlast: alles aus";
  if (coverMode() && cover.msg == CM_EARLY) return "Motor hat vorzeitig gestoppt";
  if (!meter.ok) return "Messchip antwortet nicht";
  if (isnan(meter.temp)) return "Temperaturfühler defekt";
  return "ok";
}

static void publishOut(uint8_t i) {
  if (isSwitchLike(i)) pub(gBase + "/" + two("ch", i) + "/state", outOn[i] ? "ON" : "OFF");
}

static const char *coverState() {
  if (cover.moving()) return cover.dir > 0 ? "opening" : "closing";
  if (cover.pos >= 99.5f) return "open";
  if (cover.pos >= 0 && cover.pos <= 0.5f) return "closed";
  return "stopped";
}
static void publishCover() {
  if (!coverMode()) return;
  // Position zuerst: HA entscheidet bei "stopped" nach der zuletzt gemeldeten Position, ob offen oder zu
  const float p = cover.livePos(millis());
  if (p >= 0) pub(gBase + "/rl01/position", String((int)(p + 0.5f)));
  pub(gBase + "/rl01/state", coverState());
}

static void publishIn(uint8_t i) {
  if (!inEnabled(i)) return;
  // Gekoppelte Eingänge schalten im Gerät und melden sich nicht, sonst würde HA dasselbe noch einmal auslösen.
  // Ausnahme: bei 2 Relais gehört nur der einzelne Druck dem Gerät, zum Halten braucht HA den Tastenzustand
  const bool report = !inLink(i) || (!coverMode() && inMulti(i));
  pub(gIn + "/" + two("ch", i) + "/state", keys.on[i] && report ? "ON" : "OFF");
}

static void publishEvents() {
  while (evCnt) {
    const Ev e = evq[evHead];
    evHead = (evHead + 1) % EV_MAX;
    evCnt--;
    String all;
    if (!strcmp(e.ev, "kombi")) {
      all = "{\"ch\":1,\"ch2\":2,\"event_type\":\"kombi\"}";
    } else {
      pub(gIn + "/" + two("ch", e.ch) + "/event/" + e.ev, String("{\"event_type\":\"") + e.ev + "\"}", false);
      all = String("{\"ch\":") + (e.ch + 1) + ",\"event_type\":\"" + e.ev + "\"}";
    }
    pub(gIn + "/event", all, false);
  }
}

static const char *PON_TEXT[] = {"Aus", "Ein", "Letzter Zustand"};
static const char *CK_TEXT[] = {"Tippen und halten", "Nur tippen", "Nur halten", "Tippen und halten, doppelt an HA"};
static const char *IN_TEXT[] = {"Aus", "Schalter", "Rollladen 2 Taster", "Taster", "Taster mehrfach", "Rollladen 1 Taster"};

static void publishSettings() {
  pub(gBase + "/mode/state", coverMode() ? "Rollladen" : "2 Relais");
  pub(gBase + "/power_on/state", PON_TEXT[cfg.powerOn]);
  pub(gBase + "/swap/state", cfg.swap ? "ON" : "OFF");
  pub(gBase + "/swap_in/state", cfg.inSwap ? "ON" : "OFF");
  pub(gBase + "/cover_keys/state", CK_TEXT[cfg.coverKeys]);
  pub(gBase + "/cal/state", calText());
  pub(gBase + "/msg/state", statusText());
  pub(gBase + "/rl01/laufzeit/state", String(cfg.tOpen));
  pub(gBase + "/rl01/laufzeit_zu/state", String(cfg.tClose));
  pub(gIn + "/hold/state", String(cfg.holdMs));
  for (uint8_t i = 0; i < NUM_CH; i++) pub(gBase + "/" + two("ch", i) + "/laufzeit/state", String(cfg.out[i].lz));
  for (uint8_t i = 0; i < NUM_CH; i++)
    if (isValve(i)) pub(gBase + "/" + two("ch", i) + "/max/state", String(vent.min[i]));
  for (uint8_t i = 0; i < NUM_IN; i++) {
    pub(gIn + "/" + two("ch", i) + "/link/state", inLink(i) ? "ON" : "OFF");
    pub(gIn + "/" + two("ch", i) + "/art/state", IN_TEXT[inOcc(i) ? IN_ROLL2 : inType(i)]);
  }
}

static String num(float v, uint8_t digits, bool ok = true) { return ok && !isnan(v) ? String(v, digits) : String("null"); }

static const char PER_KEY[NUM_PER + 1] = "dwmy";  // heute, Woche, Monat, Jahr
static void publishMeas() {
  String s = "{\"v\":" + num(meter.v, 1, meter.ok) + ",\"t\":" + num(meter.temp, 1) + ",\"rssi\":" + String(WiFi.RSSI());
  for (uint8_t i = 0; i < NUM_CH; i++) {
    const String n(i + 1);
    s += ",\"p" + n + "\":" + num(meter.p[i], 1, meter.ok) + ",\"a" + n + "\":" + num(meter.a[i], 2, meter.ok) + ",\"e" + n +
         "\":" + String(eTotal[i] / 1000, 3);
    for (uint8_t k = 0; k < NUM_PER; k++) s += String(",\"") + PER_KEY[k] + n + "\":" + String(ePer[k][i] / 1000, 3);
    pubP[i] = meter.p[i];
  }
  s += ",\"ps\":" + num(meter.p[0] + meter.p[1], 1, meter.ok) + ",\"as\":" + num(max(meter.a[0], meter.a[1]), 2, meter.ok) +
       ",\"es\":" + String((eTotal[0] + eTotal[1]) / 1000, 3);
  for (uint8_t k = 0; k < NUM_PER; k++) s += String(",\"") + PER_KEY[k] + "s\":" + String((ePer[k][0] + ePer[k][1]) / 1000, 3);
  s += "}";
  pub(gBase + "/meas/state", s);
  measPubAt = millis();
}

// ---------------------------------------------------------------- Discovery
static String device(const String &ident, const String &name, const char *room, bool sw = false) {
  String s = "\"device\":{\"identifiers\":[\"" + ident + "\"],\"name\":\"" + name + "\",\"model\":\"" + MODEL +
             "\",\"manufacturer\":\"xtreme house\"";
  if (sw) s += ",\"sw_version\":\"" FW_VERSION "\"";
  else s += ",\"via_device\":\"" + gBase + "\"";  // steht in Home Assistant beim Hauptgerät unter „Verbundene Geräte“
  const String area = room && room[0] ? String(room) : String(cfg.groom);  // Raum des Kanals, sonst der des Geräts
  if (area.length()) s += ",\"suggested_area\":\"" + area + "\"";
  return s + "}";
}
// Rollladen: alles in einem Gerät. 2 Relais: je Relais ein Gerät mit seinem Eingang, das erste trägt auch alles,
// was für das ganze Modul gilt
static String devName(uint8_t i) {
  const char *n = cfg.out[i].name;
  const bool own = strcmp(n, "Rollladen") && strcmp(n, i ? "Relais 2" : "Relais 1");
  if (own || !cfg.gname[0]) return n;
  return coverMode() ? String(cfg.gname) : String(cfg.gname) + " " + n;
}
static String devOf(uint8_t i) {
  if (i == 0 || coverMode()) return device(gBase, devName(0), cfg.out[0].room, true);
  return device(gBase + "_ch02", devName(1), cfg.out[1].room);
}
static uint8_t inDev(uint8_t i) { return coverMode() || inOcc(i) ? 0 : i; }
static uint32_t layoutNow() { return 1 | (inDev(1) ? 2 : 0); }
// Eine Entität anlegen (want) oder entfernen. body ohne Klammern, Kennung und Gerät
static bool entMove = false;  // Home Assistant ordnet eine Entität nur beim Anlegen einem Gerät zu: vorher löschen
static void ent(const char *comp, const String &uid, bool want, const String &body, const String &dev) {
  const String topic = String("homeassistant/") + comp + "/" + uid + "/config";
  if (!want || entMove) mqtt.publish(topic.c_str(), "", true);
  if (!want) return;
  pub(topic, "{\"unique_id\":\"" + uid + "\"," + body + "," + dev + "}");
}
static String sensorBody(const char *name, const char *key, const char *unit, const char *cls, const char *state, uint8_t digits,
                         bool diag) {
  String s = String("\"name\":\"") + name + "\",\"state_topic\":\"" + gBase + "/meas/state\",\"value_template\":\"{{ value_json." + key +
             " }}\",\"unit_of_measurement\":\"" + unit + "\",\"device_class\":\"" + cls + "\",\"state_class\":\"" + state +
             "\",\"suggested_display_precision\":" + digits;
  if (diag) s += ",\"entity_category\":\"diagnostic\"";
  return s;
}
static String topics(const String &base) { return "\"command_topic\":\"" + base + "/set\",\"state_topic\":\"" + base + "/state\""; }

static const char *compType(uint8_t g) {
  if (g == 0) return "light";
  if (g == 3) return "fan";
  if (g == 9) return "valve";
  if (g == 10) return "siren";
  if (g == G_SUMMER || g == G_TUER) return "lock";
  return "switch";
}

static void discMeter(uint8_t i, bool rl) {
  const String uid = gBase + "_" + two(rl ? "rl" : "ch", i);
  const bool want = rl ? coverMode() : isSwitchLike(i);
  const String k = rl ? String("s") : String(i + 1), dev = devOf(i);
  ent("sensor", uid + "_power", want, sensorBody("Leistung", ("p" + k).c_str(), "W", "power", "measurement", 1, false), dev);
  ent("sensor", uid + "_current", want, sensorBody("Stromstärke", ("a" + k).c_str(), "A", "current", "measurement", 2, false), dev);
  static const char *const ID[NUM_PER] = {"_today", "_week", "_month", "_year"};
  static const char *const NAME[NUM_PER] = {"Verbrauch heute", "Verbrauch Woche", "Verbrauch Monat", "Verbrauch Jahr"};
  for (uint8_t j = 0; j < NUM_PER; j++)
    ent("sensor", uid + ID[j], want, sensorBody(NAME[j], (String(PER_KEY[j]) + k).c_str(), "kWh", "energy", "total_increasing", 3, false), dev);
  ent("sensor", uid + "_energy", want, sensorBody("Verbrauch gesamt", ("e" + k).c_str(), "kWh", "energy", "total_increasing", 3, false), dev);
}

static void discOut(uint8_t i) {
  const String id = two("ch", i), uid = gBase + "_" + id, topic = gBase + "/" + id;
  const uint8_t g = cfg.out[i].gewerk;
  const String comp = compType(g);
  for (const char *t : {"switch", "light", "fan", "siren", "valve", "lock"})
    if (comp != t || !isSwitchLike(i)) ent(t, uid, false, "", "");
  if (isSwitchLike(i)) {
    String b = "\"name\":null," + topics(topic) + ",\"icon\":\"" + GEW_OUT[g].icon + "\",";
    if (comp == "valve") b += "\"payload_open\":\"ON\",\"payload_close\":\"OFF\",\"state_open\":\"ON\",\"state_closed\":\"OFF\"";
    else if (comp == "lock") b += "\"payload_unlock\":\"ON\",\"payload_lock\":\"OFF\",\"state_unlocked\":\"ON\",\"state_locked\":\"OFF\"";
    else b += "\"payload_on\":\"ON\",\"payload_off\":\"OFF\"";
    if (comp == "siren") b += ",\"command_template\":\"{{ value }}\",\"support_duration\":false,\"support_volume_set\":false";
    if (g == 4) b += ",\"device_class\":\"outlet\"";
    ent(comp.c_str(), uid, true, b, devOf(i));
  }
  ent("number", uid + "_laufzeit", isTimed(i),
      "\"name\":\"Laufzeit\"," + topics(topic + "/laufzeit") +
          ",\"min\":100,\"max\":3600000,\"step\":1,\"unit_of_measurement\":\"ms\",\"mode\":\"box\",\"entity_category\":\"config\"",
      devOf(i));
}

static void discVent(uint8_t i) {
  const String id = two("ch", i);
  ent("number", gBase + "_" + id + "_max", isValve(i),
      "\"name\":\"Maximale Öffnungszeit\",\"icon\":\"mdi:timer-lock-outline\"," + topics(gBase + "/" + id + "/max") + ",\"min\":1,\"max\":" + VENT_MAX_MIN +
          ",\"step\":1,\"unit_of_measurement\":\"min\",\"mode\":\"box\",\"entity_category\":\"config\"",
      devOf(i));
}

static void discCover() {
  const String uid = gBase + "_rl01", topic = gBase + "/rl01";
  const Gewerk &g = GEW_OUT[cfg.out[0].gewerk];
  const bool w = coverMode();
  String b = "\"name\":null," + topics(topic) + ",\"position_topic\":\"" + topic + "/position\",\"set_position_topic\":\"" + topic +
             "/position/set\",\"payload_open\":\"OPEN\",\"payload_close\":\"CLOSE\",\"payload_stop\":\"STOP\",\"icon\":\"" + g.icon + "\"";
  if (g.devclass[0]) b += String(",\"device_class\":\"") + g.devclass + "\"";
  ent("cover", uid, w, b, devOf(0));
  const String nb = ",\"min\":1000,\"max\":3600000,\"step\":1,\"unit_of_measurement\":\"ms\",\"mode\":\"box\",\"entity_category\":\"config\"";
  ent("number", uid + "_laufzeit", w, "\"name\":\"Laufzeit Auf\"," + topics(topic + "/laufzeit") + nb, devOf(0));
  ent("number", uid + "_laufzeit_zu", w, "\"name\":\"Laufzeit Zu\"," + topics(topic + "/laufzeit_zu") + nb, devOf(0));
  const String btn = ",\"payload_press\":\"PRESS\",\"entity_category\":\"config\"";
  ent("button", uid + "_cal", w, "\"name\":\"Einmessen starten\",\"icon\":\"mdi:ruler\",\"command_topic\":\"" + gBase + "/cal/set\"" + btn, devOf(0));
  ent("button", uid + "_cal_stop", w, "\"name\":\"Einmessen abbrechen\",\"icon\":\"mdi:stop\",\"command_topic\":\"" + gBase + "/calstop/set\"" + btn, devOf(0));
  ent("sensor", uid + "_cal_state", w, "\"name\":\"Einmessung\",\"icon\":\"mdi:ruler\",\"entity_category\":\"diagnostic\",\"state_topic\":\"" + gBase + "/cal/state\"", devOf(0));
  ent("switch", uid + "_swap", w, "\"name\":\"Richtung tauschen\",\"icon\":\"mdi:swap-vertical\",\"entity_category\":\"config\"," + topics(gBase + "/swap"), devOf(0));
  ent("switch", uid + "_swap_in", w, "\"name\":\"Taster tauschen\",\"icon\":\"mdi:swap-horizontal\",\"entity_category\":\"config\"," + topics(gBase + "/swap_in"), devOf(0));
  ent("select", uid + "_keys", w, "\"name\":\"Taster Bedienung\",\"icon\":\"mdi:gesture-tap-hold\",\"entity_category\":\"config\",\"options\":[\"Tippen und halten\",\"Nur tippen\",\"Nur halten\",\"Tippen und halten, doppelt an HA\"]," + topics(gBase + "/cover_keys"), devOf(0));
}

static void discMain() {
  const String dev = devOf(0);
  ent("sensor", gBase + "_voltage", true, sensorBody("Spannung", "v", "V", "voltage", "measurement", 1, true), dev);
  ent("sensor", gBase + "_temp", true, sensorBody("Temperatur", "t", "°C", "temperature", "measurement", 1, true), dev);
  ent("sensor", gBase + "_rssi", true, sensorBody("WLAN-Signal", "rssi", "dBm", "signal_strength", "measurement", 0, true), dev);
  ent("sensor", gBase + "_msg", true, "\"name\":\"Meldung\",\"icon\":\"mdi:shield-check\",\"entity_category\":\"diagnostic\",\"state_topic\":\"" + gBase + "/msg/state\"", dev);
  ent("select", gBase + "_mode", true, "\"name\":\"Betriebsart\",\"icon\":\"mdi:cog-transfer\",\"entity_category\":\"config\",\"options\":[\"2 Relais\",\"Rollladen\"]," + topics(gBase + "/mode"), dev);
  ent("switch", gBase + "_plan", true, "\"name\":\"Zeitschaltuhr\",\"icon\":\"mdi:calendar-clock\",\"entity_category\":\"config\"," + topics(gBase + "/plan_on"), dev);
  ent("sensor", gBase + "_plan_next", true, "\"name\":\"Nächste Schaltung\",\"icon\":\"mdi:clock-outline\",\"entity_category\":\"diagnostic\",\"state_topic\":\"" + gBase + "/plan_next/state\"", dev);
  ent("select", gBase + "_power_on", true, "\"name\":\"Einschaltverhalten\",\"icon\":\"mdi:power-settings\",\"entity_category\":\"config\",\"options\":[\"Aus\",\"Ein\",\"Letzter Zustand\"]," + topics(gBase + "/power_on"), dev);
}

static void discIn(uint8_t i) {
  const String id = two("ch", i), uid = gIn + "_" + id, topic = gIn + "/" + id, dev = devOf(inDev(i));
  const bool pair = inType(0) == IN_ROLL2;
  String name = cfg.in[pair ? 0 : i].name;
  if (pair) name += String(" ") + (cfg.in[i].tname[0] ? cfg.in[i].tname : i ? "Zu" : "Auf");
  if (coverMode()) name = i ? "Schließen" : "Öffnen";
  const String own = coverMode() ? String("Taster") : String(cfg.in[i].name);
  ent("binary_sensor", uid, inEnabled(i),
      "\"name\":\"" + name + "\",\"state_topic\":\"" + topic +
          "/state\",\"payload_on\":\"ON\",\"payload_off\":\"OFF\",\"icon\":\"" +
          (inGewerk(i) == G_DIMM ? "mdi:lightbulb-on" : GEW_OUT[inGewerk(i)].icon) + "\"",
      dev);
  static const char *ev[] = {"single", "double", "triple", "long"};
  static const char *label[] = {"Einzel", "Doppel", "Dreifach", "Lang"};
  for (uint8_t k = 0; k < 4; k++)
    ent("event", uid + "_" + ev[k], inTaster(i) && (k == 0 || inMulti(i)),
        "\"name\":\"" + name + " " + label[k] + "\",\"state_topic\":\"" + topic + "/event/" + ev[k] + "\",\"event_types\":[\"" + ev[k] +
            "\"],\"icon\":\"mdi:gesture-tap-button\"",
        dev);
  ent("switch", uid + "_link", !inOcc(i), "\"name\":\"" + own + " Gekoppelt\",\"icon\":\"mdi:link-variant\",\"entity_category\":\"config\"," + topics(topic + "/link"), dev);
  ent("select", uid + "_art", !inOcc(i) && !coverMode(),
      String("\"name\":\"" + own + " Eingangsart\",\"icon\":\"mdi:gesture-tap-button\",\"entity_category\":\"config\",\"options\":[\"Aus\",\"Schalter\",\"Taster\",\"Taster mehrfach\",\"Rollladen 1 Taster\"") +
          (i == 0 ? ",\"Rollladen 2 Taster\"]," : "],") + topics(topic + "/art"),
      dev);
}

// Firmware-Stand für HA
static void publishFwState() {
  const String latest = updLatest.length() ? updLatest : String(FW_VERSION);
  pub(gBase + "/fw/state", String("{\"installed_version\":\"") + FW_VERSION + "\",\"latest_version\":\"" + latest +
                               "\",\"release_url\":\"https://github.com/" UPD_REPO "/releases\",\"ip\":\"" + WiFi.localIP().toString() + "\"}");
}
static void discFw() {
  ent("update", gBase + "_fw", true,
      "\"name\":\"Firmware\",\"state_topic\":\"" + gBase +
          "/fw/state\",\"value_template\":\"{{ dict(value_json.items()|rejectattr(0,'eq','ip'))|tojson }}\",\"entity_category\":\"config\",\"device_class\":\"firmware\"",
      devOf(0));
  pub(xhIpDiscoveryTopic(gBase), xhIpDiscoveryPayload(gBase, devName(0), MODEL, cfg.out[0].room[0] ? cfg.out[0].room : cfg.groom));
  pub(xhRebootDiscoveryTopic(gBase), xhRebootDiscoveryPayload(gBase, devName(0), MODEL, cfg.out[0].room[0] ? cfg.out[0].room : cfg.groom, FW_VERSION));
}

// Ein Schritt je loop()-Durchlauf, damit Taster und Rollladen dabei nicht warten müssen
static void discoveryTick() {
  if (!pubStep || !mqtt.connected()) return;
  entMove = haLayout != layoutNow() && (pubStep == 11 || (!haLayout && pubStep >= 3));
  switch (pubStep++) {
    case 1: discFw(); break;
    case 2: discMain(); break;
    case 3: discOut(0); discVent(0); break;
    case 4: discOut(1); discVent(1); break;
    case 5: discCover(); break;
    case 6: discMeter(0, false); break;
    case 7: discMeter(1, false); break;
    case 8: discMeter(0, true); break;
    case 9:
      ent("number", gIn + "_hold", true, "\"name\":\"Taster Haltezeit\",\"icon\":\"mdi:timer-outline\",\"entity_category\":\"config\",\"min\":100,\"max\":5000,\"step\":50,\"unit_of_measurement\":\"ms\",\"mode\":\"box\"," + topics(gIn + "/hold"), devOf(0));
      break;
    case 10: discIn(0); break;
    case 11: discIn(1); break;
    default:
      pubStep = 0;
      if (haLayout != layoutNow()) logDirty = true;
      haLayout = layoutNow();
      publishFwState();
      publishSettings();
      dirtyPlan = true;
      publishMeas();
      for (uint8_t i = 0; i < NUM_CH; i++) dirtyOut[i] = dirtyIn[i] = true;
      cover.changed = true;
      pub(availTopic(), "online");  // zuletzt, damit HA die Zustände schon kennt
  }
}

// ---------------------------------------------------------------- Zeitschaltuhr
// Passt die Schaltzeit zur jetzigen Betriebsart? Sonst bleibt sie gespeichert und wird übersprungen
static bool planFits(const XhSlot &s) {
  if (coverMode()) return s.ch == 1 && (s.act == XP_OPEN || s.act == XP_CLOSE || s.act == XP_POS);
  return s.act <= XP_ON && isSwitchLike(s.ch - 1);
}
static String planWhat(const XhSlot &s) {
  if (s.act == XP_POS) return "auf " + String(xhSlotVal(s)) + " %";
  if (coverMode()) return s.act == XP_OPEN ? "Auf" : "Zu";
  return devName(s.ch - 1) + (s.act == XP_ON ? " An" : " Aus");
}
// Was sich planen lässt, für Weboberfläche und Home Assistant
static String planInfo() {
  String s = "\"max\":" + String(XH_PLAN_MAX) + ",\"ch\":[";
  if (coverMode()) {
    s += "{\"c\":1,\"n\":\"" + devName(0) + "\",\"a\":[\"open\",\"close\",\"pos\"]}";
  } else {
    bool first = true;
    for (uint8_t i = 0; i < NUM_CH; i++) {
      if (!isSwitchLike(i)) continue;
      s += String(first ? "" : ",") + "{\"c\":" + (i + 1) + ",\"n\":\"" + devName(i) + "\",\"a\":[\"on\",\"off\"]}";
      first = false;
    }
  }
  return s + "]";
}
static void publishPlan() {
  pub(gBase + "/plan/info", "{" + planInfo() + "}");
  pub(gBase + "/plan/state", xhPlanJson(plan));
  pub(gBase + "/plan_on/state", plan.on ? "ON" : "OFF");
}
static void setPlan(const XhPlan &p) {
  dirtyPlan = true;  // auch ohne Änderung melden, Home Assistant wartet auf die Bestätigung
  if (!memcmp(&plan, &p, sizeof(plan))) return;
  plan = p;
  EEPROM.put(PLAN_OFF, plan);
  EEPROM.commit();
}

// ---------------------------------------------------------------- Befehle
enum Op : uint8_t { OP_SET, OP_GO, OP_STOP, OP_CAL, OP_CALSTOP, OP_SWAP, OP_SWAPIN, OP_COVERKEYS, OP_MODE, OP_PON, OP_LINK, OP_ART, OP_HOLD, OP_LZ, OP_LZZ, OP_LZCH, OP_VENT };
struct Cmd { Op op; uint8_t ch; long v; };

static void coverSettings() {  // Einstellungen -> Rollladen
  cover.tOpen = cfg.tOpen;
  cover.tClose = cfg.tClose;
  cover.calibrated = cfg.calibrated;
}

static void exec(const Cmd &c) {
  switch (c.op) {
    case OP_SET: switchCmd(c.ch, c.v); return;
    case OP_GO: coverGo(c.v); return;
    case OP_STOP: coverStop(); return;
    case OP_CAL:
      if (!coverMode()) return;
      if (mayTurnOn()) cover.startCal(millis(), meter.ok);
      else cover.cal = CAL_BLOCKED;
      logDirty = dirtySet = true;
      return;
    case OP_VENT:
      vent.min[c.ch] = clampU(c.v, 1, VENT_MAX_MIN);
      saveVent();
      dirtySet = true;
      return;
    case OP_CALSTOP: allOff(); dirtySet = true; return;
    default: break;
  }
  const Settings before = cfg;
  switch (c.op) {
    case OP_SWAP:
      if (!coverMode() || cfg.swap == (c.v ? 1 : 0)) break;
      cover.setSwap(millis(), c.v);
      cfg.swap = cover.swap;
      cfg.tOpen = cover.tOpen;
      cfg.tClose = cover.tClose;
      logDirty = true;
      break;
    case OP_MODE:
      if (coverMode() == (c.v == 1)) break;
      allOff();
      cfg.out[0].type = c.v == 1 ? TYPE_ROLLLADEN : TYPE_SCHALTER;
      if (c.v == 1 && !GEW_OUT[cfg.out[0].gewerk].devclass[0]) cfg.out[0].gewerk = G_ROLLLADEN;
      if (c.v != 1 && GEW_OUT[cfg.out[0].gewerk].devclass[0]) cfg.out[0].gewerk = G_FREI;
      cover.pos = -1;
      break;
    case OP_SWAPIN: cfg.inSwap = c.v ? 1 : 0; break;
    case OP_COVERKEYS: cfg.coverKeys = c.v; break;
    case OP_PON: cfg.powerOn = c.v; break;
    case OP_LINK: cfg.in[c.ch].link = c.v; dirtyIn[c.ch] = true; break;
    case OP_ART: cfg.in[c.ch].type = c.v; break;
    case OP_HOLD: cfg.holdMs = clampU(c.v, 100, 5000); break;
    case OP_LZ: cfg.tOpen = c.v < 1000 ? 1000 : c.v; cfg.calibrated = 0; break;
    case OP_LZZ: cfg.tClose = c.v < 1000 ? 1000 : c.v; cfg.calibrated = 0; break;
    case OP_LZCH: cfg.out[c.ch].lz = c.v; break;
    default: break;
  }
  sanitize(cfg);
  dirtySet = true;
  if (!memcmp(&before, &cfg, sizeof(cfg))) return;
  coverSettings();
  applyKeys();
  saveSettings();
  if (c.op == OP_MODE || c.op == OP_ART) pubStep = 1;
}

// Eine fällige Schaltzeit. Die Zeitschaltuhr hebt keine Schutzabschaltung auf und stört keine Einmessung
static void planFire(const XhSlot &s) {
  if (!planFits(s) || cover.calibrating() || (prot != PROT_OK && s.act != XP_OFF)) return;
  switch (s.act) {
    case XP_OFF: case XP_ON: exec({OP_SET, (uint8_t)(s.ch - 1), s.act == XP_ON}); break;
    case XP_OPEN: exec({OP_GO, 0, 100}); break;
    case XP_CLOSE: exec({OP_GO, 0, 0}); break;
    case XP_POS: exec({OP_GO, 0, xhSlotVal(s)}); break;
  }
}
static void planTick() {
  static uint32_t at = 0;
  static String shown;
  if (planNewPending) {
    planNewPending = false;
    setPlan(planNew);
  }
  const bool dirty = dirtyPlan && mqtt.connected() && !pubStep;
  if (!dirty && millis() - at < 1000) return;
  at = millis();
  const time_t now = time(nullptr);
  planClock.tick(plan, now, planFire);
  if (!mqtt.connected() || pubStep) return;
  if (dirty) {
    dirtyPlan = false;
    publishPlan();
  }
  const String next = xhPlanNextText(plan, now, planFits, planWhat);
  if (!dirty && next == shown) return;
  shown = next;
  pub(gBase + "/plan_next/state", next);
}

// Befehle aus der Weboberfläche: ausgeführt werden sie in loop()
static Cmd cmdq[8];
static volatile uint8_t cmdHead = 0, cmdCnt = 0;
static bool queueCmd(Op op, uint8_t ch = 0, long v = 0) {
  if (cmdCnt >= 8) return false;
  cmdq[(cmdHead + cmdCnt) % 8] = {op, ch, v};
  cmdCnt = cmdCnt + 1;
  return true;
}
static void runCmds() {
  while (cmdCnt) {
    const Cmd c = cmdq[cmdHead];
    cmdHead = (cmdHead + 1) % 8;
    cmdCnt = cmdCnt - 1;
    exec(c);
  }
}

static void scheduleRestart() {
  restartPending = true;
  restartAt = millis() + 1500;
}

static int indexOf(const char *const *list, uint8_t n, const String &s) {
  for (uint8_t k = 0; k < n; k++)
    if (s == list[k]) return k;
  return -1;
}

static void onMessage(char *topic, byte *payload, unsigned int len) {
  const String t(topic);
  String p;
  p.reserve(len);
  for (unsigned int k = 0; k < len; k++) p += (char)payload[k];
  if (t == xhRebootTopic(gBase)) {
    scheduleRestart();
    return;
  }
  const bool isIn = t.startsWith(gIn + "/");
  if (!t.endsWith("/set")) return;
  const String r = t.substring((isIn ? gIn : gBase).length() + 1, t.length() - 4);
  const bool isNum = p.length() && isDigit(p[0]);
  if (isIn) {
    if (r == "hold") {
      if (isNum) exec({OP_HOLD, 0, p.toInt()});
      return;
    }
    const int ch = r.substring(2, 4).toInt() - 1;
    if (!r.startsWith("ch") || ch < 0 || ch >= NUM_IN) return;
    if (r.endsWith("/link")) exec({OP_LINK, (uint8_t)ch, p == "ON"});
    else if (r.endsWith("/art")) {
      const int k = indexOf(IN_TEXT, 6, p);
      if (k >= 0) exec({OP_ART, (uint8_t)ch, k});
    }
    return;
  }
  if (r == "plan") {
    XhPlan np = plan;
    DynamicJsonDocument d(3072);
    if (!deserializeJson(d, p) && xhPlanParse(d.as<JsonObjectConst>(), np, NUM_CH)) setPlan(np);
    else dirtyPlan = true;  // abgelehnt: den gültigen Stand noch einmal melden
  } else if (r == "plan_on") {
    if (p != "ON" && p != "OFF") return;
    XhPlan np = plan;
    np.on = p == "ON";
    setPlan(np);
  } else if (r == "rl01") {
    if (p == "OPEN") exec({OP_GO, 0, 100});
    else if (p == "CLOSE") exec({OP_GO, 0, 0});
    else if (p == "STOP") exec({OP_STOP, 0, 0});
  } else if (r == "rl01/position") {
    if (isNum) exec({OP_GO, 0, p.toInt()});
  } else if (r == "rl01/laufzeit") {
    if (isNum) exec({OP_LZ, 0, p.toInt()});
  } else if (r == "rl01/laufzeit_zu") {
    if (isNum) exec({OP_LZZ, 0, p.toInt()});
  } else if (r == "cal") exec({OP_CAL, 0, 0});
  else if (r == "calstop") exec({OP_CALSTOP, 0, 0});
  else if (r == "swap") exec({OP_SWAP, 0, p == "ON"});
  else if (r == "swap_in") exec({OP_SWAPIN, 0, p == "ON"});
  else if (r == "cover_keys") {
    const int k = indexOf(CK_TEXT, 4, p);
    if (k >= 0) exec({OP_COVERKEYS, 0, k});
  } else if (r == "mode") {
    if (p == "Rollladen" || p == "2 Relais") exec({OP_MODE, 0, p == "Rollladen"});
  } else if (r == "power_on") {
    const int k = indexOf(PON_TEXT, 3, p);
    if (k >= 0) exec({OP_PON, 0, k});
  } else if (r.startsWith("ch")) {
    const int ch = r.substring(2, 4).toInt() - 1;
    if (ch < 0 || ch >= NUM_CH) return;
    if (r.length() == 4 && (p == "ON" || p == "OFF")) exec({OP_SET, (uint8_t)ch, p == "ON"});
    else if (r.endsWith("/laufzeit") && isNum) exec({OP_LZCH, (uint8_t)ch, p.toInt()});
    else if (r.endsWith("/max") && isNum && p.toInt() > 0) exec({OP_VENT, (uint8_t)ch, p.toInt()});
  }
}

// ---------------------------------------------------------------- WLAN, MQTT, LED
static WifiJoin wifiJoin;

static void setupWifi() {
  wifiJoin.have[0] = net.ssid1[0];
  wifiJoin.have[1] = net.ssid2[0];
  wifiJoin.startScan = [] { WiFi.scanNetworks(true); };
  wifiJoin.scanCount = [] { return (int)WiFi.scanComplete(); };
  wifiJoin.endScan = [] { WiFi.scanDelete(); };
  wifiJoin.scanCell = [](int i, WifiCell &c) {
    const String ssid = WiFi.SSID(i);
    if (!ssid.length() || (ssid != net.ssid1 && ssid != net.ssid2)) return false;
    memcpy(c.bssid, WiFi.BSSID(i), 6);
    c.channel = WiFi.channel(i);
    c.rssi = WiFi.RSSI(i);
    c.net = ssid == net.ssid1 ? 0 : 1;
    return true;
  };
  wifiJoin.join = [](const WifiCell &c) {
    const char *pass = c.net ? net.pass2 : net.pass1;
    WiFi.begin(c.net ? net.ssid2 : net.ssid1, pass[0] ? pass : nullptr, c.channel, c.channel ? c.bssid : nullptr);
  };
  wifiJoin.failed = [] {
    const wl_status_t st = WiFi.status();
    return st == WL_CONNECT_FAILED || st == WL_WRONG_PASSWORD || st == WL_NO_SSID_AVAIL;
  };
}

static void wifiTick() {
  if (WiFi.status() == WL_CONNECTED) {
    wifiLostSince = 0;
    wifiJoin.connected(millis());
    if (apOn) {
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      apOn = false;
    }
    return;
  }
  if (!wifiLostSince) wifiLostSince = max(1UL, millis());  // nie in der Zukunft, sonst öffnet das Setup-Netz sofort
  if (!apOn && (millis() - wifiLostSince > AP_AFTER_MS || (!net.ssid1[0] && !net.ssid2[0]))) {
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(AP_SSID);  // offen, nur solange kein WLAN verbunden ist
    apOn = true;
  }
  if (!xhWifiScanBusy()) wifiJoin.tick(millis(), apOn ? 30000 : 5000);  // im Setup-Netz seltener, die Suche stört dessen Verbindung
}

static void mqttTick() {
  static uint32_t lastTry = 0;
  if (mqtt.connected() || WiFi.status() != WL_CONNECTED || !net.mqttHost[0]) return;
  if (millis() - lastTry < 5000 || cover.moving()) return;
  lastTry = millis();
  if (!mqtt.connect((gBase + "-fw").c_str(), net.mqttUser[0] ? net.mqttUser : nullptr, net.mqttPass[0] ? net.mqttPass : nullptr,
                    availTopic().c_str(), 0, true, "offline"))
    return;
  for (const String &b : {gBase, gIn}) {
    mqtt.subscribe((b + "/+/set").c_str());
    mqtt.subscribe((b + "/+/+/set").c_str());
  }
  pubStep = 1;
}

// Leuchtet nicht, wenn alles läuft. Schnell: kein WLAN, langsam: kein MQTT, dauerhaft: Schutz hat abgeschaltet
static void ledTick() {
  bool on = false;
  if (prot != PROT_OK) on = true;
  else if (WiFi.status() != WL_CONNECTED) on = (millis() / 150) & 1;
  else if (!mqtt.connected()) on = (millis() / 1000) & 1;
  digitalWrite(PIN_LED, on ? LOW : HIGH);
}

// Taster am Gerät: Relais 1 umschalten bzw. Rollladen fahren und stoppen
static void buttonTick() {
  static uint8_t cnt = 0;
  static bool down = false;
  static uint32_t last = 0;
  if (millis() - last < 10) return;
  last = millis();
  const bool d = digitalRead(PIN_BUTTON) == LOW;
  if (d == down) {
    cnt = 0;
    return;
  }
  if (++cnt < 3) return;
  cnt = 0;
  down = d;
  if (!d) return;
  if (coverMode()) coverToggle();
  else switchCmd(0, !outOn[0]);
}

#include "web.h"

// ---------------------------------------------------------------- Setup / Loop
void setup() {
  for (uint8_t i = 0; i < NUM_CH; i++) {
    digitalWrite(PIN_RELAY[i], LOW);
    pinMode(PIN_RELAY[i], OUTPUT);
  }
  for (uint8_t i = 0; i < NUM_IN; i++) pinMode(PIN_INPUT[i], INPUT);
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  digitalWrite(PIN_LED, HIGH);
  pinMode(PIN_LED, OUTPUT);

  EEPROM.begin(EEPROM_SIZE);
  loadAll();
  xhClockRestore(TZ_LOCAL, planClock.last);  // läuft nach einem Neustart auch ohne WLAN weiter
  char id[8];
  snprintf(id, sizeof(id), "%06x", ESP.getChipId());
  gBase = String("xh25_") + id;
  gIn = gBase + "_in";
  cover.relays = coverRelays;
  cover.swap = cfg.swap;
  coverSettings();
  loadLog();

  // Einschaltverhalten. Rollladen, Ventile, Impulse und Türöffner laufen nach einem Neustart nie von selbst los
  for (uint8_t i = 0; i < NUM_CH; i++) {
    if (!isSwitchLike(i) || isTimed(i) || isValve(i) || cfg.out[i].gewerk == G_TUER) continue;
    if (cfg.powerOn == PON_EIN || (cfg.powerOn == PON_LETZTER && ((recLast.relays >> i) & 1))) relayRaw(i, true);
  }

  valveTicker.attach_ms(250, valveGuard);

  if (bootCount() >= 5) {
    memset(net.ssid1, 0, sizeof(net.ssid1));
    memset(net.pass1, 0, sizeof(net.pass1));
    memset(net.ssid2, 0, sizeof(net.ssid2));
    memset(net.pass2, 0, sizeof(net.pass2));
    saveNet();
    uint32_t w = BOOT_OK;
    ESP.flashWrite(BOOT_ADDR + bootSlot * 4, &w, 4);
  }

  Wire.begin(PIN_SDA, PIN_SCL);
  keys.edge = onEdge;
  keys.gesture = onGesture;
  keys.held = onHeld;
  keys.kombi = onKombi;
  applyKeys();
  delay(50);
  keys.init(readInputs(millis()));
  schedule_recurrent_function_us(whileWaiting, 10000);

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  xhHostBegin(cfg.gname, gBase.c_str());
  WiFi.setAutoReconnect(true);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  setupWifi();
#ifdef XH25_SIM
  static auto h1 = WiFi.onStationModeConnected([](const WiFiEventStationModeConnected &e) { simLog += String(millis()) + " verbunden " + e.ssid + " Kanal " + e.channel + " " + String(e.bssid[5], HEX) + "\\n"; });
  static auto h2 = WiFi.onStationModeDisconnected([](const WiFiEventStationModeDisconnected &e) { if (simLog.length() < 1500) simLog += String(millis()) + " getrennt " + e.ssid + " Grund " + e.reason + "\\n"; });
  static auto h3 = WiFi.onStationModeGotIP([](const WiFiEventStationModeGotIP &e) { simLog += String(millis()) + " IP " + e.ip.toString() + "\\n"; });
#endif
  mqtt.setServer(net.mqttHost, net.mqttPort);
  mqtt.setBufferSize(1100);
  mqtt.setSocketTimeout(4);
  mqtt.setCallback(onMessage);
  setupWeb();
}

static void timeTick() {
  xhClockKeep(planClock.last);
  static bool started = false;
  if (started || WiFi.status() != WL_CONNECTED) return;
  started = true;
  static String gw;  // configTime merkt sich nur den Zeiger
  gw = WiFi.gatewayIP().toString();
  configTime(TZ_LOCAL, gw.c_str(), "pool.ntp.org");  // zuerst der Router
}

void loop() {
  loopAt = millis();
  scanInputs();
  buttonTick();
  runCmds();
  planTick();
  measureTick();
  const uint32_t now = millis();
  coverTick();
  if (coverMode() && cover.calibrated && !cfg.calibrated) {  // gerade eingemessen
    cfg.calibrated = 1;
    cfg.tOpen = cover.tOpen;
    cfg.tClose = cover.tClose;
    saveSettings();
  }
  for (uint8_t i = 0; i < NUM_CH; i++) {
    if (timedUntil[i] && (int32_t)(now - timedUntil[i]) >= 0) {
      timedUntil[i] = 0;
      relayRaw(i, false);
      logDirty = true;
    }
  }
  applyPending();
  ledTick();
  wifiTick();
  xhWifiScanTick(wifiJoin.state != WifiJoin::SCAN);
  timeTick();
  xhHostTick(cfg.gname, gBase.c_str());
  mqttTick();
  mqtt.loop();
  bootDone();

  static uint32_t liveAt = 0, fwAt = 0;
  if (cover.changed) {
    cover.changed = false;
    logDirty = dirtySet = true;
    if (mqtt.connected() && !pubStep) publishCover();
    liveAt = now;
  } else if (cover.moving() && now - liveAt >= 1000) {
    liveAt = now;
    publishCover();
  }
  saveLog();
  if (mqtt.connected()) {
    if (pubStep) {
      discoveryTick();
    } else {
      publishEvents();
      for (uint8_t i = 0; i < NUM_CH; i++) {
        if (dirtyOut[i]) { dirtyOut[i] = false; publishOut(i); }
        if (dirtyIn[i]) { dirtyIn[i] = false; publishIn(i); }
      }
      if (dirtySet) { dirtySet = false; publishSettings(); }
      bool jump = false;
      for (uint8_t i = 0; i < NUM_CH; i++) jump |= fabsf(meter.p[i] - pubP[i]) >= 3;
      if (now - measPubAt > 30000 || (jump && now - measPubAt > 900)) publishMeas();
      if (now - fwAt > 60000) {
        fwAt = now;
        publishFwState();
        pub(availTopic(), "online");
      }
    }
  } else if (evCnt) {
    evCnt = 0;  // ohne Verbindung verfallen Tastendrücke, sonst kämen sie viel zu spät an
  }
  // Die Prüfung blockiert loop() einige Sekunden: nicht während einer Fahrt, eines Impulses oder kurz nach einem Druck
  if (!cover.moving() && !cover.calibrating() && !timedUntil[0] && !timedUntil[1] && now - lastInputAt > 10000) updateTick();
  // Kein Weg zurück ins WLAN: neu starten, aber nur solange nichts eingeschaltet ist
  const bool quiet = !digitalRead(PIN_RELAY[0]) && !digitalRead(PIN_RELAY[1]) && !cover.moving() && !cover.calibrating() && now - lastInputAt > 10000;
  if (!restartPending && xhWifiRescue(net.ssid1[0] || net.ssid2[0], quiet)) scheduleRestart();
  if (restartPending && (int32_t)(millis() - restartAt) >= 0) {
    if (coverMode()) cover.stop(millis());  // laufende Fahrt beenden, die erreichte Position bleibt erhalten
    logDirty = true;
    saveLog(true);
    if (factoryPending) {
      for (int k = 0; k < EEPROM_SIZE; k++) EEPROM.write(k, 0xFF);
      EEPROM.commit();
      for (uint8_t k = 0; k < 3; k++) ESP.flashEraseSector(FS_PHYS_ADDR / SECTOR + k);
    }
    if (mqtt.connected()) pub(availTopic(), "offline");
    mqtt.disconnect();
    delay(50);
    ESP.restart();
  }
  delay(2);  // Prozessor kurz ruhen lassen, hält das kleine Gehäuse kühler
}
