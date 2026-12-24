#include "settings.h"

#include "actions.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

void copy_str(char* dst, size_t cap, const char* src) {
  if (cap == 0) {
    return;
  }
  if (src == nullptr) {
    src = "";
  }
  size_t n = strlen(src);
  if (n >= cap) {
    n = cap - 1;
  }
  memcpy(dst, src, n);
  dst[n] = '\0';
}

bool parse_u32(const char* text, uint32_t* out) {
  if (text == nullptr || text[0] == '\0') {
    return false;
  }
  char* end = nullptr;
  const unsigned long value = strtoul(text, &end, 10);
  if (end == text) {
    return false;
  }
  while (*end == ' ') {
    end++;
  }
  if (*end != '\0') {
    return false;
  }
  *out = (uint32_t)value;
  return true;
}

bool parse_tenths(const char* text, uint16_t* out, const char** error) {
  char buf[24];
  if (text == nullptr || text[0] == '\0') {
    *error = "Wahrscheinlichkeit fehlt";
    return false;
  }
  const size_t n = strlen(text);
  if (n >= sizeof(buf)) {
    *error = "Wahrscheinlichkeit ist unleserlich";
    return false;
  }
  for (size_t i = 0; i < n; i++) {
    buf[i] = (text[i] == ',') ? '.' : text[i];
  }
  buf[n] = '\0';
  char* end = nullptr;
  const float value = strtof(buf, &end);
  if (end == buf) {
    *error = "Wahrscheinlichkeit ist unleserlich";
    return false;
  }
  while (*end == ' ') {
    end++;
  }
  if (*end != '\0' || value < 0.f || value > 100.f) {
    *error = "Wahrscheinlichkeit muss zwischen 0 und 100 liegen";
    return false;
  }
  int tenths = (int)(value * 10.f + 0.5f);
  if (tenths < 0) {
    tenths = 0;
  }
  if (tenths > 1000) {
    tenths = 1000;
  }
  *out = (uint16_t)tenths;
  return true;
}

bool valid_host(const char* host) {
  if (host == nullptr || host[0] == '\0') {
    return true;
  }
  const size_t n = strlen(host);
  if (n > 63) {
    return false;
  }
  for (size_t i = 0; i < n; i++) {
    const char c = host[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
    if (!ok) {
      return false;
    }
  }
  return true;
}

bool valid_osc_path(const char* path) {
  if (path == nullptr || path[0] != '/') {
    return false;
  }
  const size_t n = strlen(path);
  if (n < 2 || n > 48) {
    return false;
  }
  for (size_t i = 0; i < n; i++) {
    const unsigned char c = (unsigned char)path[i];
    if (c < 0x21 || c > 0x7e) {
      return false;
    }
  }
  return true;
}

bool parse_mode(const char* text, TriggerMode* mode) {
  if (text == nullptr) {
    return false;
  }
  if (strcmp(text, "function") == 0) {
    *mode = MODE_FUNCTION;
    return true;
  }
  if (strcmp(text, "pulse") == 0) {
    *mode = MODE_FUNCTION_PULSE;
    return true;
  }
  if (strcmp(text, "widget") == 0) {
    *mode = MODE_WIDGET;
    return true;
  }
  if (strcmp(text, "osc") == 0) {
    *mode = MODE_OSC;
    return true;
  }
  return false;
}

}  // namespace

const char* trigger_mode_name(TriggerMode mode) {
  switch (mode) {
    case MODE_FUNCTION:
      return "function";
    case MODE_FUNCTION_PULSE:
      return "pulse";
    case MODE_WIDGET:
      return "widget";
    case MODE_OSC:
      return "osc";
  }
  return "function";
}

void settings_set_defaults(Settings* settings) {
  memset(settings, 0, sizeof(*settings));
  settings->qlc_port = 9999;
  settings->osc_port = 7700;
  copy_str(settings->osc_path, sizeof(settings->osc_path), "/grobhand/hit");
  settings->probability_tenths = 50;
  settings->pity_after = 0;
  settings->lockout_ms = 30000;
  settings->pulse_ms = 200;
  settings->mode = MODE_FUNCTION;
  settings->led_diag = 1;
  settings->led_hit = 0;
  settings->led_active_low = 0;
  settings->led_wifi = 1;
  settings->beep = 1;
  settings->beep_passive = 0;
  settings->button_nc = 0;
  settings->miss_action = -1;
}

bool settings_apply_show(Settings* settings, const ShowInput* in, const char** error) {
  const char* unused = "";
  if (error == nullptr) {
    error = &unused;
  }
  *error = "Eingabe unvollständig";
  if (settings == nullptr || in == nullptr) {
    return false;
  }

  Settings next = *settings;

  if (!parse_tenths(in->probability ? in->probability : "", &next.probability_tenths, error)) {
    return false;
  }

  uint32_t lockout_s = 0;
  if (!parse_u32(in->lockout_s ? in->lockout_s : "", &lockout_s) || lockout_s > 3600u) {
    *error = "Sperrzeit muss eine Zahl zwischen 0 und 3600 Sekunden sein";
    return false;
  }
  next.lockout_ms = lockout_s * 1000u;

  uint32_t pity = 0;
  if (!parse_u32(in->pity_after ? in->pity_after : "", &pity) || pity > 500u) {
    *error = "Die Grenze der Fehlversuche muss zwischen 0 und 500 liegen";
    return false;
  }
  next.pity_after = (uint16_t)pity;

  if (!parse_mode(in->mode ? in->mode : "", &next.mode)) {
    *error = "Unbekannter Modus";
    return false;
  }

  const char* host = in->host ? in->host : "";
  if (!valid_host(host)) {
    *error = "QLC+-Adresse: IP oder Hostname, ohne Leerzeichen";
    return false;
  }
  copy_str(next.qlc_host, sizeof(next.qlc_host), host);

  uint32_t port = 0;
  if (!parse_u32(in->port ? in->port : "", &port) || port < 1u || port > 65535u) {
    *error = "QLC+-Port muss zwischen 1 und 65535 liegen";
    return false;
  }
  next.qlc_port = (uint16_t)port;

  uint32_t osc_port = 0;
  if (!parse_u32(in->osc_port ? in->osc_port : "", &osc_port) || osc_port < 1u ||
      osc_port > 65535u) {
    *error = "OSC-Port muss zwischen 1 und 65535 liegen";
    return false;
  }
  next.osc_port = (uint16_t)osc_port;

  const char* path = in->osc_path ? in->osc_path : "";
  if (path[0] == '\0') {
    if (next.mode == MODE_OSC) {
      *error = "OSC-Pfad fehlt, zum Beispiel /grobhand/hit";
      return false;
    }
    copy_str(next.osc_path, sizeof(next.osc_path), "/grobhand/hit");
  } else if (!valid_osc_path(path)) {
    *error = "OSC-Pfad muss mit / beginnen und aus sichtbaren Zeichen bestehen";
    return false;
  } else {
    copy_str(next.osc_path, sizeof(next.osc_path), path);
  }

  int ids[kMaxActions];
  uint8_t weights[kMaxActions];
  const int parsed = parse_action_ids(in->actions ? in->actions : "", ids, weights, kMaxActions,
                                      kMaxActionEntries);
  if (parsed == -1) {
    *error = "Aktionen sind Funktions- oder Widget-IDs, getrennt durch Komma";
    return false;
  }
  if (parsed == -2) {
    *error = "Höchstens 16 verschiedene Aktionen";
    return false;
  }
  if (parsed == -3) {
    *error = "Höchstens 32 Einträge, Wiederholungen mitgezählt";
    return false;
  }
  if (!format_action_ids(ids, weights, parsed, next.actions, sizeof(next.actions))) {
    *error = "Aktionsliste ist zu lang";
    return false;
  }

  const char* miss = in->miss_action ? in->miss_action : "";
  while (*miss == ' ') {
    miss++;
  }
  if (*miss == '\0') {
    next.miss_action = -1;
  } else {
    uint32_t miss_id = 0;
    if (*miss < '0' || *miss > '9' || !parse_u32(miss, &miss_id) || miss_id > 1000000u) {
      *error = "Nieten-Aktion ist eine einzelne ID oder leer";
      return false;
    }
    next.miss_action = (int32_t)miss_id;
  }

  uint32_t pulse = 0;
  if (!parse_u32(in->pulse_ms ? in->pulse_ms : "", &pulse) || pulse < 30u || pulse > 60000u) {
    *error = "Impulsdauer muss zwischen 30 und 60000 ms liegen";
    return false;
  }
  next.pulse_ms = (uint16_t)pulse;

  const char* user = in->qlc_user ? in->qlc_user : "";
  if (strlen(user) > 32) {
    *error = "QLC+-Benutzer ist zu lang";
    return false;
  }
  copy_str(next.qlc_user, sizeof(next.qlc_user), user);

  if (in->clear_qlc_pass) {
    next.qlc_pass[0] = '\0';
  } else if (in->qlc_pass != nullptr && in->qlc_pass[0] != '\0') {
    if (strlen(in->qlc_pass) > 64) {
      *error = "QLC+-Passwort ist zu lang";
      return false;
    }
    copy_str(next.qlc_pass, sizeof(next.qlc_pass), in->qlc_pass);
  }

  next.led_diag = in->led_diag ? 1 : 0;
  next.led_hit = in->led_hit ? 1 : 0;
  next.led_active_low = in->led_active_low ? 1 : 0;
  next.led_wifi = in->led_wifi ? 1 : 0;
  next.beep = in->beep ? 1 : 0;
  next.beep_passive = in->beep_passive ? 1 : 0;
  next.button_nc = in->button_nc ? 1 : 0;

  *settings = next;
  *error = nullptr;
  return true;
}

bool settings_apply_wifi(Settings* settings, const char* ssid, const char* password,
                         int clear_password, const char** error) {
  const char* unused = "";
  if (error == nullptr) {
    error = &unused;
  }
  if (settings == nullptr) {
    *error = "Interner Fehler";
    return false;
  }
  if (ssid == nullptr) {
    ssid = "";
  }
  if (strlen(ssid) > 32) {
    *error = "WLAN-Name ist zu lang";
    return false;
  }
  Settings next = *settings;
  copy_str(next.ssid, sizeof(next.ssid), ssid);
  if (clear_password || next.ssid[0] == '\0') {
    next.password[0] = '\0';
  } else if (password != nullptr && password[0] != '\0') {
    if (strlen(password) > 64) {
      *error = "WLAN-Passwort ist zu lang";
      return false;
    }
    copy_str(next.password, sizeof(next.password), password);
  }
  *settings = next;
  *error = nullptr;
  return true;
}
