#pragma once

#include <stdint.h>

enum TriggerMode : uint8_t {
  MODE_FUNCTION = 0,
  MODE_FUNCTION_PULSE = 1,
  MODE_WIDGET = 2,
  MODE_OSC = 3,
};

struct Settings {
  char ssid[33];
  char password[65];
  char qlc_host[64];
  uint16_t qlc_port;
  uint16_t osc_port;
  char osc_path[49];
  char actions[257];
  int32_t miss_action;  // -1 = bei einer Niete nichts senden
  char qlc_user[33];
  char qlc_pass[65];
  uint16_t probability_tenths;
  uint16_t pity_after;
  uint32_t lockout_ms;
  uint16_t pulse_ms;
  TriggerMode mode;
  uint8_t led_diag;
  uint8_t led_hit;
  uint8_t led_active_low;
  uint8_t led_wifi;
  uint8_t beep;
  uint8_t beep_passive;
  uint8_t button_nc;
};

struct ShowInput {
  const char* probability;
  const char* lockout_s;
  const char* pity_after;
  const char* mode;
  const char* host;
  const char* port;
  const char* osc_port;
  const char* osc_path;
  const char* actions;
  const char* miss_action;
  const char* pulse_ms;
  const char* qlc_user;
  const char* qlc_pass;
  int clear_qlc_pass;
  int led_diag;
  int led_hit;
  int led_active_low;
  int led_wifi;
  int beep;
  int beep_passive;
  int button_nc;
};

static const int kMaxActions = 16;       // verschiedene IDs
static const int kMaxActionEntries = 32;  // Einträge samt Wiederholungen (Gewicht)

void settings_set_defaults(Settings* settings);
bool settings_apply_show(Settings* settings, const ShowInput* in, const char** error);
bool settings_apply_wifi(Settings* settings, const char* ssid, const char* password,
                         int clear_password, const char** error);
const char* trigger_mode_name(TriggerMode mode);
