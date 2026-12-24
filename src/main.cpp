#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <ETH.h>
#include <Preferences.h>
#include <SPI.h>
#include <WebServer.h>
#include <WebSocketsClient.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_system.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "actions.h"
#include "chance.h"
#include "json_util.h"
#include "osc_packet.h"
#include "page.h"
#include "settings.h"

namespace {

constexpr int kPinButton = 27;
constexpr int kPinLedDiag = 2;
constexpr int kPinLedHit = 26;
constexpr int kPinLedWifi = 33;
constexpr int kPinBeep = 32;
// W5500 am VSPI-Bus.
constexpr int kPinEthSck = 18;
constexpr int kPinEthMiso = 19;
constexpr int kPinEthMosi = 23;
constexpr int kPinEthCs = 5;
constexpr int kPinEthRst = 4;
constexpr int kPinEthIrq = 25;
constexpr uint32_t kBeepMs = 50;
constexpr uint32_t kDebounceMs = 40;
constexpr uint32_t kJoinTimeoutMs = 18000;
constexpr uint32_t kSendGraceMs = 3000;
// Verkehr: LED kurz aus, danach mindestens so lange an, damit Dauerverkehr sichtbar blinkt.
constexpr uint32_t kTrafficOffMs = 40;
constexpr uint32_t kTrafficCycleMs = 120;

// Zustand des WLANs. NET_OFF heißt: LAN trägt, WLAN ist aus.
enum NetState : uint8_t { NET_JOINING, NET_ONLINE, NET_AP, NET_OFF };

Settings settings;
ChanceState chance;
NetState net_state = NET_AP;
bool mdns_started = false;
bool allow_ap_fallback = true;
bool eth_started = false;
bool eth_up = false;
// Taster beim Start gehalten: Einrichtungs-AP bleibt auch bei LAN an.
bool setup_forced = false;
uint32_t traffic_at = 0;

WebServer http(80);
DNSServer dns;
WiFiUDP osc_udp;
WebSocketsClient* qlc = nullptr;
bool qlc_connected = false;
IPAddress qlc_ip;
bool qlc_ip_ok = false;

char fn_cache[5000];
char last_summary[96];
char history[25];

uint32_t presses = 0;
uint32_t hits = 0;
uint32_t misses = 0;
uint32_t locked = 0;
uint32_t failures = 0;

uint32_t join_started = 0;
uint32_t diag_until = 0;
uint32_t hit_until = 0;
bool hit_lamp_on = false;
bool beep_on = false;
bool beep_ledc = false;
uint32_t beep_off_at = 0;

bool want_qlc = false;
bool want_wifi = false;
bool want_reboot = false;
uint32_t action_at = 0;

uint32_t last_qlc_ping = 0;
uint32_t last_resolve = 0;

struct Pending {
  bool active;
  int id;
  bool miss;
  uint8_t phase;
  uint32_t stop_at;
  uint32_t give_up_at;
};

Pending pending{};

struct Button {
  bool ready;
  bool stable;
  bool last_raw;
  uint32_t changed_at;
};

Button button{};

struct TextBuf {
  char* data;
  size_t cap;
  size_t used;
  bool ok;
};

void appendf(TextBuf* buf, const char* fmt, ...) {
  if (!buf->ok) {
    return;
  }
  va_list args;
  va_start(args, fmt);
  const size_t left = buf->cap - buf->used;
  const int wrote = vsnprintf(buf->data + buf->used, left, fmt, args);
  va_end(args);
  if (wrote < 0 || (size_t)wrote >= left) {
    buf->ok = false;
    return;
  }
  buf->used += (size_t)wrote;
}

void copy_pref(char* dst, size_t cap, const String& value) {
  size_t n = value.length();
  if (n >= cap) {
    n = cap - 1;
  }
  memcpy(dst, value.c_str(), n);
  dst[n] = '\0';
}

void loadSettings() {
  settings_set_defaults(&settings);
  Preferences prefs;
  if (!prefs.begin("grobhand", true)) {
    return;
  }
  if (prefs.isKey("ssid")) {
    copy_pref(settings.ssid, sizeof(settings.ssid), prefs.getString("ssid", ""));
    copy_pref(settings.password, sizeof(settings.password), prefs.getString("pass", ""));
    copy_pref(settings.qlc_host, sizeof(settings.qlc_host), prefs.getString("host", ""));
    copy_pref(settings.osc_path, sizeof(settings.osc_path), prefs.getString("opath", "/grobhand/hit"));
    copy_pref(settings.actions, sizeof(settings.actions), prefs.getString("acts", ""));
    copy_pref(settings.qlc_user, sizeof(settings.qlc_user), prefs.getString("quser", ""));
    copy_pref(settings.qlc_pass, sizeof(settings.qlc_pass), prefs.getString("qpass", ""));
    settings.qlc_port = prefs.getUShort("port", settings.qlc_port);
    settings.osc_port = prefs.getUShort("oport", settings.osc_port);
    settings.probability_tenths = prefs.getUShort("prob", settings.probability_tenths);
    settings.pity_after = prefs.getUShort("pity", settings.pity_after);
    settings.lockout_ms = prefs.getUInt("lock", settings.lockout_ms);
    settings.pulse_ms = prefs.getUShort("pulse", settings.pulse_ms);
    settings.mode = (TriggerMode)prefs.getUChar("mode", settings.mode);
    settings.led_diag = prefs.getUChar("ldiag", settings.led_diag);
    settings.led_hit = prefs.getUChar("lhit", settings.led_hit);
    settings.led_active_low = prefs.getUChar("lalow", settings.led_active_low);
    settings.led_wifi = prefs.getUChar("lwifi", settings.led_wifi);
    settings.beep = prefs.getUChar("beep", settings.beep);
    settings.beep_passive = prefs.getUChar("bpass", settings.beep_passive);
    settings.button_nc = prefs.getUChar("bnc", settings.button_nc);
    settings.miss_action = prefs.getInt("miss", settings.miss_action);
  }
  prefs.end();
  if (settings.mode > MODE_OSC) {
    settings.mode = MODE_FUNCTION;
  }
  if (settings.osc_path[0] == '\0') {
    strncpy(settings.osc_path, "/grobhand/hit", sizeof(settings.osc_path) - 1);
  }
}

void saveSettings() {
  Preferences prefs;
  if (!prefs.begin("grobhand", false)) {
    Serial.println("Einstellungen nicht geschrieben");
    return;
  }
  prefs.putString("ssid", settings.ssid);
  prefs.putString("pass", settings.password);
  prefs.putString("host", settings.qlc_host);
  prefs.putString("opath", settings.osc_path);
  prefs.putString("acts", settings.actions);
  prefs.putInt("miss", settings.miss_action);
  prefs.putString("quser", settings.qlc_user);
  prefs.putString("qpass", settings.qlc_pass);
  prefs.putUShort("port", settings.qlc_port);
  prefs.putUShort("oport", settings.osc_port);
  prefs.putUShort("prob", settings.probability_tenths);
  prefs.putUShort("pity", settings.pity_after);
  prefs.putUInt("lock", settings.lockout_ms);
  prefs.putUShort("pulse", settings.pulse_ms);
  prefs.putUChar("mode", settings.mode);
  prefs.putUChar("ldiag", settings.led_diag);
  prefs.putUChar("lhit", settings.led_hit);
  prefs.putUChar("lalow", settings.led_active_low);
  prefs.putUChar("lwifi", settings.led_wifi);
  prefs.putUChar("beep", settings.beep);
  prefs.putUChar("bpass", settings.beep_passive);
  prefs.putUChar("bnc", settings.button_nc);
  prefs.end();
}

bool rawPressed() {
  const int level = digitalRead(kPinButton);
  if (settings.button_nc) {
    return level == HIGH;
  }
  return level == LOW;
}

void writeDiag(bool on) {
  bool level = on;
  if (settings.led_active_low) {
    level = !level;
  }
  digitalWrite(kPinLedDiag, level ? HIGH : LOW);
}

void prepareHitPin() {
  if (settings.led_hit) {
    digitalWrite(kPinLedHit, LOW);
    pinMode(kPinLedHit, OUTPUT);
  } else {
    pinMode(kPinLedHit, INPUT);
    hit_lamp_on = false;
  }
}

void prepareWifiLed() {
  if (settings.led_wifi) {
    pinMode(kPinLedWifi, OUTPUT);
    digitalWrite(kPinLedWifi, LOW);
  } else {
    pinMode(kPinLedWifi, INPUT);
  }
}

void prepareBeep() {
  beep_on = false;
  if (beep_ledc) {
    ledcWriteTone(kPinBeep, 0);
    ledcDetach(kPinBeep);
    beep_ledc = false;
  }
  if (!settings.beep) {
    pinMode(kPinBeep, INPUT);
    return;
  }
  if (settings.beep_passive) {
    ledcAttach(kPinBeep, 2000, 8);
    ledcWriteTone(kPinBeep, 0);
    beep_ledc = true;
    return;
  }
  pinMode(kPinBeep, OUTPUT);
  digitalWrite(kPinBeep, LOW);
}

void startBeep(uint32_t now) {
  if (!settings.beep) {
    return;
  }
  if (settings.beep_passive) {
    ledcWriteTone(kPinBeep, 1850);
  } else {
    digitalWrite(kPinBeep, HIGH);
  }
  beep_on = true;
  beep_off_at = now + kBeepMs;
}

void serviceBeep(uint32_t now) {
  if (!beep_on || (int32_t)(now - beep_off_at) < 0) {
    return;
  }
  beep_on = false;
  if (settings.beep && settings.beep_passive) {
    ledcWriteTone(kPinBeep, 0);
    return;
  }
  if (settings.beep) {
    digitalWrite(kPinBeep, LOW);
  }
}

bool isOnline() {
  return eth_up || net_state == NET_ONLINE;
}

// Jeder eigene Verkehr (HTTP, OSC, QLC+) lässt die Netz-LED kurz zucken.
void noteTraffic(uint32_t now) {
  if (traffic_at != 0 && (uint32_t)(now - traffic_at) < kTrafficCycleMs) {
    return;
  }
  traffic_at = now | 1u;
}

void serviceWifiLed(uint32_t now) {
  if (!settings.led_wifi) {
    return;
  }
  bool on = false;
  if (isOnline()) {
    on = traffic_at == 0 || (uint32_t)(now - traffic_at) >= kTrafficOffMs;
  } else if (net_state == NET_JOINING) {
    on = ((now / 250) % 2) == 0;
  }
  digitalWrite(kPinLedWifi, on ? HIGH : LOW);
}

void flashDiag(uint32_t now) {
  if (!settings.led_diag) {
    return;
  }
  diag_until = now + 90;
}

void flashHit(uint32_t now) {
  if (!settings.led_hit) {
    return;
  }
  digitalWrite(kPinLedHit, HIGH);
  hit_lamp_on = true;
  hit_until = now + 700;
}

void serviceLeds(uint32_t now) {
  bool diag = false;
  if (settings.led_diag) {
    if (diag_until != 0 && (int32_t)(now - diag_until) < 0) {
      diag = true;
    } else if (net_state == NET_AP) {
      diag = ((now / 700) % 2) == 0;
    } else if (net_state == NET_JOINING) {
      diag = ((now / 140) % 2) == 0;
    }
  }
  writeDiag(diag);
  serviceWifiLed(now);
  serviceBeep(now);
  if (hit_lamp_on && (int32_t)(now - hit_until) >= 0) {
    digitalWrite(kPinLedHit, LOW);
    hit_lamp_on = false;
  }
}

void setSummary(const char* text) {
  strncpy(last_summary, text, sizeof(last_summary) - 1);
  last_summary[sizeof(last_summary) - 1] = '\0';
}

void pushHistory(ChanceResult result) {
  size_t n = strlen(history);
  if (n >= 24) {
    memmove(history, history + 1, 23);
    history[23] = '\0';
    n = 23;
  }
  const char mark = result == CHANCE_HIT ? '*' : result == CHANCE_LOCKED ? '-' : '.';
  history[n] = mark;
  history[n + 1] = '\0';
}

// Ohne Aktions-ID (id < 0) geht der Wert an den OSC-Pfad selbst, sonst an Pfad/ID.
bool sendOsc(int id, float value) {
  char path[64];
  const char* target = settings.osc_path;
  if (id >= 0) {
    if (!osc_action_path(path, sizeof(path), settings.osc_path, id)) {
      return false;
    }
    target = path;
  }
  uint8_t packet[160];
  const size_t n = osc_write_float(packet, sizeof(packet), target, value);
  if (n == 0 || !qlc_ip_ok || !isOnline()) {
    return false;
  }
  if (!osc_udp.beginPacket(qlc_ip, settings.osc_port)) {
    return false;
  }
  osc_udp.write(packet, n);
  if (osc_udp.endPacket() != 1) {
    return false;
  }
  noteTraffic(millis());
  return true;
}

bool qlcSend(const char* msg) {
  if (qlc == nullptr || !qlc->sendTXT(msg)) {
    return false;
  }
  noteTraffic(millis());
  return true;
}

bool sendStart(int id) {
  char msg[96];
  switch (settings.mode) {
    case MODE_FUNCTION:
    case MODE_FUNCTION_PULSE:
      if (qlc == nullptr || !qlc_connected) {
        return false;
      }
      snprintf(msg, sizeof(msg), "QLC+API|setFunctionStatus|%d|1", id);
      return qlcSend(msg);
    case MODE_WIDGET:
      if (qlc == nullptr || !qlc_connected) {
        return false;
      }
      snprintf(msg, sizeof(msg), "%d|255", id);
      return qlcSend(msg);
    case MODE_OSC:
      return sendOsc(id, 1.0f);
  }
  return false;
}

bool sendStop(int id) {
  char msg[96];
  switch (settings.mode) {
    case MODE_FUNCTION_PULSE:
      if (qlc == nullptr || !qlc_connected) {
        return false;
      }
      snprintf(msg, sizeof(msg), "QLC+API|setFunctionStatus|%d|0", id);
      return qlcSend(msg);
    case MODE_WIDGET:
      if (qlc == nullptr || !qlc_connected) {
        return false;
      }
      snprintf(msg, sizeof(msg), "%d|0", id);
      return qlcSend(msg);
    case MODE_OSC:
      return sendOsc(id, 0.0f);
    case MODE_FUNCTION:
      return true;
  }
  return false;
}

bool needsRelease() {
  return settings.mode == MODE_FUNCTION_PULSE || settings.mode == MODE_WIDGET ||
         settings.mode == MODE_OSC;
}

void describeStart(int id) {
  char buf[96];
  const char* what = pending.miss ? "Niete" : "Treffer";
  if (settings.mode == MODE_OSC) {
    char path[64];
    if (id < 0 || !osc_action_path(path, sizeof(path), settings.osc_path, id)) {
      snprintf(path, sizeof(path), "%s", settings.osc_path);
    }
    snprintf(buf, sizeof(buf), "%s, OSC %s", what, path);
  } else if (settings.mode == MODE_WIDGET) {
    snprintf(buf, sizeof(buf), "%s, Widget %d", what, id);
  } else {
    snprintf(buf, sizeof(buf), "%s, Funktion %d", what, id);
  }
  setSummary(buf);
  Serial.println(buf);
}

void servicePending(uint32_t now) {
  if (!pending.active) {
    return;
  }
  if (pending.phase == 0) {
    if (sendStart(pending.id)) {
      describeStart(pending.id);
      if (needsRelease()) {
        pending.phase = 1;
        pending.stop_at = now + settings.pulse_ms;
        pending.give_up_at = pending.stop_at + kSendGraceMs;
      } else {
        pending.active = false;
      }
      return;
    }
    if ((int32_t)(now - pending.give_up_at) >= 0) {
      pending.active = false;
      failures++;
      setSummary(pending.miss ? "Niete, Senden fehlgeschlagen" : "Treffer, Senden fehlgeschlagen");
      Serial.println("Senden fehlgeschlagen");
    }
    return;
  }
  if ((int32_t)(now - pending.stop_at) < 0) {
    return;
  }
  if (sendStop(pending.id) || (int32_t)(now - pending.give_up_at) >= 0) {
    pending.active = false;
  }
}

bool queueAction(uint32_t now, int forced_id, bool miss = false) {
  if (pending.active) {
    setSummary("vorherige Aktion läuft noch");
    return false;
  }
  int ids[kMaxActions];
  uint8_t weights[kMaxActions];
  const int count =
      parse_action_ids(settings.actions, ids, weights, kMaxActions, kMaxActionEntries);
  // OSC kommt ohne IDs aus und sendet dann an den Pfad selbst (id bleibt -1).
  if (forced_id < 0 && count <= 0 && settings.mode != MODE_OSC) {
    setSummary("keine Aktion hinterlegt");
    failures++;
    return false;
  }
  int id = -1;
  if (forced_id >= 0) {
    id = forced_id;
  } else if (count > 0) {
    const int index = pick_action(weights, count, chance.last_index, esp_random());
    chance.last_index = index;
    id = ids[index];
  }
  setSummary("sende …");
  pending.active = true;
  pending.id = id;
  pending.miss = miss;
  pending.phase = 0;
  pending.give_up_at = now + kSendGraceMs;
  servicePending(now);
  return true;
}

void onPress(uint32_t now) {
  presses++;
  startBeep(now);
  const ChanceConfig cfg{settings.probability_tenths, settings.pity_after, settings.lockout_ms};
  const ChanceResult result = chance_on_press(cfg, chance, now, esp_random());
  pushHistory(result);
  if (result == CHANCE_LOCKED) {
    locked++;
    setSummary("gesperrt");
    Serial.println("Druck: gesperrt");
    return;
  }
  if (result == CHANCE_MISS) {
    misses++;
    setSummary("Stille");
    Serial.printf("Druck: Stille (%u in Folge)\n", chance.misses_in_row);
    // Läuft noch eine Aktion, fällt die Niete still aus statt einen Fehler zu zählen.
    if (settings.miss_action >= 0 && !pending.active) {
      queueAction(now, settings.miss_action, true);
    }
    return;
  }
  hits++;
  flashDiag(now);
  flashHit(now);
  queueAction(now, -1);
}

void pollButton(uint32_t now) {
  const bool raw = rawPressed();
  if (!button.ready) {
    button.ready = true;
    button.last_raw = raw;
    button.stable = raw;
    button.changed_at = now;
    return;
  }
  if (raw != button.last_raw) {
    button.last_raw = raw;
    button.changed_at = now;
  }
  if ((uint32_t)(now - button.changed_at) < kDebounceMs || raw == button.stable) {
    return;
  }
  button.stable = raw;
  if (raw) {
    onPress(now);
  }
}

void resolveHost() {
  qlc_ip_ok = false;
  if (settings.qlc_host[0] == '\0') {
    return;
  }
  if (qlc_ip.fromString(settings.qlc_host)) {
    qlc_ip_ok = true;
    return;
  }
  if (!isOnline()) {
    return;
  }
  qlc_ip_ok = Network.hostByName(settings.qlc_host, qlc_ip) == 1;
}

void onQlcEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {
    case WStype_CONNECTED:
      qlc_connected = true;
      Serial.println("QLC+ verbunden");
      if (qlc != nullptr) {
        qlcSend("QLC+API|getFunctionsList");
      }
      break;
    case WStype_DISCONNECTED:
      qlc_connected = false;
      Serial.println("QLC+ getrennt");
      break;
    case WStype_TEXT:
      noteTraffic(millis());
      if (payload == nullptr) {
        break;
      }
      if (length >= 24 && memcmp(payload, "QLC+API|getFunctionsList", 24) == 0) {
        size_t n = length;
        if (n >= sizeof(fn_cache)) {
          n = sizeof(fn_cache) - 1;
        }
        memcpy(fn_cache, payload, n);
        fn_cache[n] = '\0';
      } else if (length >= 22 && memcmp(payload, "QLC+API|getWidgetsList", 22) == 0) {
        size_t n = length;
        if (n >= sizeof(fn_cache)) {
          n = sizeof(fn_cache) - 1;
        }
        memcpy(fn_cache, payload, n);
        fn_cache[n] = '\0';
      }
      break;
    default:
      break;
  }
}

void connectQlc() {
  delete qlc;
  qlc = nullptr;
  qlc_connected = false;
  if (!isOnline() || settings.mode == MODE_OSC || settings.qlc_host[0] == '\0') {
    return;
  }
  qlc = new WebSocketsClient();
  qlc->onEvent(onQlcEvent);
  // begin() leert die Anmeldung. Protokoll leer lassen, QLC+ erwartet keins.
  qlc->begin(settings.qlc_host, settings.qlc_port, "/qlcplusWS", "");
  qlc->setReconnectInterval(4000);
  if (settings.qlc_user[0] != '\0') {
    qlc->setAuthorization(settings.qlc_user, settings.qlc_pass);
  }
  last_qlc_ping = millis();
}

void enterAp() {
  if (!eth_up) {
    delete qlc;
    qlc = nullptr;
    qlc_connected = false;
  }
  net_state = NET_AP;
  dns.stop();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  delay(50);
  WiFi.softAP("Grobhand");
  delay(50);
  dns.start(53, "*", WiFi.softAPIP());
  Serial.print("Einrichtung http://");
  Serial.println(WiFi.softAPIP());
}

void enterSta() {
  allow_ap_fallback = true;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  delay(50);
  WiFi.setSleep(false);
  WiFi.setHostname("grobhand");
  WiFi.setAutoReconnect(true);
  WiFi.begin(settings.ssid, settings.password);
  net_state = NET_JOINING;
  join_started = millis();
  Serial.printf("Verbinde mit %s\n", settings.ssid);
}

// LAN trägt: WLAN samt AP abschalten, sonst laufen zwei Wege ins Show-Netz.
void wifiOff() {
  if (net_state == NET_OFF) {
    return;
  }
  dns.stop();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  net_state = NET_OFF;
  Serial.println("WLAN aus, LAN trägt");
}

// LAN hat Vorrang, dann das Show-WLAN, sonst der Einrichtungs-AP.
void startWifi() {
  if (eth_up && !setup_forced) {
    wifiOff();
  } else if (setup_forced || settings.ssid[0] == '\0') {
    enterAp();
  } else {
    enterSta();
  }
}

void startOnlineServices() {
  if (!mdns_started) {
    mdns_started = MDNS.begin("grobhand");
    if (mdns_started) {
      MDNS.addService("http", "tcp", 80);
    }
  }
  resolveHost();
  connectQlc();
}

void onOnline() {
  allow_ap_fallback = false;
  net_state = NET_ONLINE;
  Serial.print("WLAN ");
  Serial.println(WiFi.localIP());
  startOnlineServices();
}

void startEth() {
  SPI.begin(kPinEthSck, kPinEthMiso, kPinEthMosi);
  eth_started = ETH.begin(ETH_PHY_W5500, 1, kPinEthCs, kPinEthIrq, kPinEthRst, SPI);
  if (!eth_started) {
    Serial.println("W5500 nicht gefunden, nur WLAN");
  }
}

void onEthUp() {
  Serial.print("LAN ");
  Serial.println(ETH.localIP());
  if (!setup_forced) {
    wifiOff();
  }
  qlc_ip_ok = false;
  startOnlineServices();
}

void onEthDown() {
  Serial.println("LAN weg");
  delete qlc;
  qlc = nullptr;
  qlc_connected = false;
  qlc_ip_ok = false;
  if (net_state == NET_OFF) {
    startWifi();
  } else if (net_state == NET_ONLINE) {
    startOnlineServices();
  }
}

// Kabel gezogen meldet linkUp() sofort, die DHCP-Adresse verfällt erst viel später.
void serviceEth() {
  const bool up = eth_started && ETH.linkUp() && ETH.hasIP();
  if (up == eth_up) {
    return;
  }
  eth_up = up;
  if (up) {
    onEthUp();
  } else {
    onEthDown();
  }
}

IPAddress currentIp() {
  if (net_state == NET_AP) {
    return WiFi.softAPIP();
  }
  if (eth_up) {
    return ETH.localIP();
  }
  return WiFi.localIP();
}

void sendJsonError(int code, const char* message) {
  char escaped[180];
  char body[240];
  if (!json_escape(message, escaped, sizeof(escaped))) {
    http.send(code, "application/json; charset=utf-8", "{\"ok\":false}");
    return;
  }
  snprintf(body, sizeof(body), "{\"ok\":false,\"error\":\"%s\"}", escaped);
  http.send(code, "application/json; charset=utf-8", body);
}

void sendPage() {
  http.sendHeader("Cache-Control", "no-store");
  http.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

void handleStatus() {
  char body[2048];
  TextBuf buf{body, sizeof(body), 0, true};
  char ssid_e[160];
  char host_e[140];
  char path_e[120];
  char user_e[80];
  char acts_e[280];
  char miss_s[12] = "";
  char last_e[200];
  if (!json_escape(settings.ssid, ssid_e, sizeof(ssid_e)) ||
      !json_escape(settings.qlc_host, host_e, sizeof(host_e)) ||
      !json_escape(settings.osc_path, path_e, sizeof(path_e)) ||
      !json_escape(settings.qlc_user, user_e, sizeof(user_e)) ||
      !json_escape(settings.actions, acts_e, sizeof(acts_e)) ||
      !json_escape(last_summary, last_e, sizeof(last_e))) {
    http.send(500, "application/json", "{\"ok\":false}");
    return;
  }
  const IPAddress ip = currentIp();
  const char* net = net_state == NET_AP ? "ap" : isOnline() ? "online" : "joining";
  const char* link = eth_up ? "lan" : net_state == NET_ONLINE ? "wlan" : "";
  const String lan_ip = eth_up ? ETH.localIP().toString() : String("");
  if (settings.miss_action >= 0) {
    snprintf(miss_s, sizeof(miss_s), "%ld", (long)settings.miss_action);
  }
  char prob[8];
  snprintf(prob, sizeof(prob), "%u.%u", settings.probability_tenths / 10,
           settings.probability_tenths % 10);
  appendf(&buf,
          "{\"net\":\"%s\",\"link\":\"%s\",\"lan_ip\":\"%s\",\"ip\":\"%s\",\"ssid\":\"%s\",\"qlc\":%s,\"mode\":\"%s\","
          "\"host\":\"%s\",\"port\":%u,\"osc_port\":%u,\"osc_path\":\"%s\","
          "\"actions\":\"%s\",\"miss_action\":\"%s\",\"user\":\"%s\",\"prob\":\"%s\",\"lockout_s\":%lu,"
          "\"pity_after\":%u,\"pulse_ms\":%u,\"led_diag\":%u,\"led_hit\":%u,"
          "\"led_active_low\":%u,\"led_wifi\":%u,\"beep\":%u,\"beep_passive\":%u,"
          "\"button_nc\":%u,\"presses\":%lu,\"hits\":%lu,"
          "\"misses\":%lu,\"locked\":%lu,\"failures\":%lu,\"streak\":%u,"
          "\"history\":\"%s\",\"last\":\"%s\"}",
          net, link, lan_ip.c_str(), ip.toString().c_str(), ssid_e, qlc_connected ? "true" : "false",
          trigger_mode_name(settings.mode), host_e, settings.qlc_port, settings.osc_port, path_e,
          acts_e, miss_s, user_e, prob, (unsigned long)(settings.lockout_ms / 1000ul), settings.pity_after,
          settings.pulse_ms, settings.led_diag, settings.led_hit, settings.led_active_low,
          settings.led_wifi, settings.beep, settings.beep_passive, settings.button_nc,
          (unsigned long)presses, (unsigned long)hits, (unsigned long)misses,
          (unsigned long)locked, (unsigned long)failures, chance.misses_in_row, history, last_e);
  if (!buf.ok) {
    http.send(500, "application/json", "{\"ok\":false}");
    return;
  }
  http.send(200, "application/json; charset=utf-8", body);
}

ShowInput readShowInput(String& prob, String& lockout, String& pity, String& mode, String& host,
                        String& port, String& osc_port, String& path, String& actions, String& miss, String& pulse,
                        String& user, String& pass) {
  prob = http.arg("prob");
  lockout = http.arg("lockout_s");
  pity = http.arg("pity_after");
  mode = http.arg("mode");
  host = http.arg("host");
  port = http.arg("port");
  osc_port = http.arg("osc_port");
  path = http.arg("osc_path");
  actions = http.arg("actions");
  miss = http.arg("miss_action");
  pulse = http.arg("pulse_ms");
  user = http.arg("qlc_user");
  pass = http.arg("qlc_pass");
  ShowInput in{};
  in.probability = prob.c_str();
  in.lockout_s = lockout.c_str();
  in.pity_after = pity.c_str();
  in.mode = mode.c_str();
  in.host = host.c_str();
  in.port = port.c_str();
  in.osc_port = osc_port.c_str();
  in.osc_path = path.c_str();
  in.actions = actions.c_str();
  in.miss_action = miss.c_str();
  in.pulse_ms = pulse.c_str();
  in.qlc_user = user.c_str();
  in.qlc_pass = pass.c_str();
  in.clear_qlc_pass = http.hasArg("clear_qlc_pass") ? 1 : 0;
  in.led_diag = http.hasArg("led_diag") ? 1 : 0;
  in.led_hit = http.hasArg("led_hit") ? 1 : 0;
  in.led_active_low = http.hasArg("led_active_low") ? 1 : 0;
  in.led_wifi = http.hasArg("led_wifi") ? 1 : 0;
  in.beep = http.hasArg("beep") ? 1 : 0;
  in.beep_passive = http.hasArg("beep_passive") ? 1 : 0;
  in.button_nc = http.hasArg("button_nc") ? 1 : 0;
  return in;
}

void handleShow() {
  String prob, lockout, pity, mode, host, port, osc_port, path, actions, miss, pulse, user, pass;
  const ShowInput in = readShowInput(prob, lockout, pity, mode, host, port, osc_port, path, actions,
                                     miss, pulse, user, pass);
  const char* error = nullptr;
  if (!settings_apply_show(&settings, &in, &error)) {
    sendJsonError(400, error != nullptr ? error : "Eingabe ungültig");
    return;
  }
  saveSettings();
  prepareHitPin();
  prepareWifiLed();
  prepareBeep();
  chance.last_index = -1;
  qlc_ip_ok = false;
  want_qlc = true;
  action_at = millis() + 200;
  http.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void handleWifi() {
  String ssid = http.arg("ssid");
  String pass = http.arg("password");
  const char* error = nullptr;
  if (!settings_apply_wifi(&settings, ssid.c_str(), pass.c_str(),
                           http.hasArg("clear_password") ? 1 : 0, &error)) {
    sendJsonError(400, error != nullptr ? error : "WLAN ungültig");
    return;
  }
  saveSettings();
  want_wifi = true;
  action_at = millis() + 400;
  http.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void handleTest() {
  int forced = -1;
  if (http.hasArg("id") && http.arg("id").length() > 0) {
    forced = http.arg("id").toInt();
  }
  const uint32_t now = millis();
  flashDiag(now);
  flashHit(now);
  startBeep(now);
  if (!queueAction(now, forced)) {
    sendJsonError(409, last_summary);
    return;
  }
  http.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void handleQlcQuery() {
  const String cmd = http.arg("cmd");
  if (cmd != "getFunctionsList" && cmd != "getWidgetsList") {
    sendJsonError(400, "Unbekannte Abfrage");
    return;
  }
  if (qlc == nullptr || !qlc_connected) {
    sendJsonError(409, "QLC+ ist nicht verbunden");
    return;
  }
  String message = "QLC+API|";
  message += cmd;
  qlcSend(message.c_str());
  http.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void handleCache() {
  http.send(200, "text/plain; charset=utf-8", fn_cache);
}

void handleReset() {
  Preferences prefs;
  if (prefs.begin("grobhand", false)) {
    prefs.clear();
    prefs.end();
  }
  settings_set_defaults(&settings);
  want_reboot = true;
  action_at = millis() + 300;
  http.send(200, "application/json; charset=utf-8", "{\"ok\":true}");
}

void handleSerial() {
  while (Serial.available() > 0) {
    const char key = (char)Serial.read();
    if (key == 't') {
      const uint32_t now = millis();
      flashDiag(now);
      flashHit(now);
      startBeep(now);
      queueAction(now, -1);
    } else if (key == 's') {
      Serial.printf("Drücke %lu, Treffer %lu, IP %s, QLC %s\n", (unsigned long)presses,
                    (unsigned long)hits, currentIp().toString().c_str(),
                    qlc_connected ? "ja" : "nein");
    }
  }
}

// Jede HTTP-Anfrage zählt als Verkehr für die Netz-LED.
template <void (*Handler)()>
void traced() {
  noteTraffic(millis());
  Handler();
}

void startHttp() {
  http.on("/", HTTP_GET, traced<sendPage>);
  http.on("/api/status", HTTP_GET, traced<handleStatus>);
  http.on("/api/show", HTTP_POST, traced<handleShow>);
  http.on("/api/wifi", HTTP_POST, traced<handleWifi>);
  http.on("/api/test", HTTP_POST, traced<handleTest>);
  http.on("/api/qlc", HTTP_POST, traced<handleQlcQuery>);
  http.on("/api/qlc-cache", HTTP_GET, traced<handleCache>);
  http.on("/api/reset", HTTP_POST, traced<handleReset>);
  http.on("/favicon.ico", HTTP_GET, []() { http.send(204, "text/plain", ""); });
  const char* probes[] = {"/generate_204", "/gen_204", "/hotspot-detect.html",
                          "/connecttest.txt", "/ncsi.txt", "/fwlink"};
  for (const char* path : probes) {
    http.on(path, HTTP_GET, traced<sendPage>);
  }
  http.onNotFound([]() {
    noteTraffic(millis());
    if (http.method() == HTTP_GET) {
      sendPage();
      return;
    }
    http.send(404, "text/plain; charset=utf-8", "nicht da");
  });
  http.begin();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(50);
  Serial.println("Grobhandtaster");
  pinMode(kPinButton, INPUT_PULLUP);
  loadSettings();
  pinMode(kPinLedDiag, OUTPUT);
  writeDiag(false);
  prepareHitPin();
  prepareWifiLed();
  prepareBeep();
  chance_reset(&chance);
  setSummary("noch kein Druck");

  delay(30);
  bool setup_hold = false;
  if (rawPressed()) {
    const uint32_t started = millis();
    while (rawPressed() && (uint32_t)(millis() - started) < 2500) {
      delay(20);
    }
    setup_hold = rawPressed() && (uint32_t)(millis() - started) >= 2500;
  }

  if (setup_hold) {
    Serial.println("Taster beim Start gehalten: Einrichtung");
  }
  setup_forced = setup_hold;
  // Der Hostname gilt für LAN und WLAN, er muss vor dem Start der Schnittstellen stehen.
  Network.setHostname("grobhand");
  // LAN und WLAN starten parallel. Bekommt das LAN eine Adresse, geht das WLAN aus.
  startEth();
  startWifi();
  // Sockets erst nach WiFi.mode(), vorher steht der lwIP-Stack noch nicht.
  osc_udp.begin(9001);
  startHttp();
}

void loop() {
  const uint32_t now = millis();
  http.handleClient();
  if (net_state == NET_AP) {
    dns.processNextRequest();
  }
  if (qlc != nullptr) {
    qlc->loop();
  }
  pollButton(now);
  servicePending(now);
  serviceLeds(now);
  handleSerial();
  serviceEth();

  if (net_state == NET_JOINING && WiFi.status() == WL_CONNECTED) {
    onOnline();
  } else if (net_state == NET_JOINING && (uint32_t)(now - join_started) > kJoinTimeoutMs) {
    if (allow_ap_fallback) {
      Serial.println("WLAN nicht erreicht");
      enterAp();
    } else {
      Serial.println("WLAN erneut versuchen");
      WiFi.disconnect();
      WiFi.begin(settings.ssid, settings.password);
      join_started = now;
    }
  } else if (net_state == NET_ONLINE && WiFi.status() != WL_CONNECTED) {
    Serial.println("WLAN weg");
    allow_ap_fallback = false;
    net_state = NET_JOINING;
    join_started = now;
    qlc_connected = false;
    WiFi.reconnect();
  }

  if (qlc_connected && qlc != nullptr && (uint32_t)(now - last_qlc_ping) > 20000) {
    last_qlc_ping = now;
    qlcSend("QLC+API|isProjectLoaded");
  }
  if (isOnline() && settings.mode == MODE_OSC && !qlc_ip_ok &&
      (uint32_t)(now - last_resolve) > 5000) {
    last_resolve = now;
    resolveHost();
  }

  if ((want_qlc || want_wifi || want_reboot) && (int32_t)(now - action_at) >= 0) {
    if (want_reboot) {
      ESP.restart();
    }
    if (want_wifi) {
      want_wifi = false;
      // Wer ein WLAN speichert, ist mit der Einrichtung fertig.
      setup_forced = false;
      startWifi();
    }
    if (want_qlc) {
      want_qlc = false;
      resolveHost();
      connectQlc();
    }
  }
}
