#include "actions.h"
#include "chance.h"
#include "json_util.h"
#include "osc_packet.h"
#include "settings.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define EXPECT(cond)                                                       \
  do {                                                                     \
    if (!(cond)) {                                                         \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
      failures++;                                                          \
    }                                                                      \
  } while (0)

static void test_chance() {
  ChanceConfig cfg{1000, 0, 0};
  ChanceState state;
  chance_reset(&state);
  EXPECT(chance_on_press(cfg, state, 1000, 0) == CHANCE_HIT);
  EXPECT(chance_on_press(cfg, state, 1001, 999) == CHANCE_HIT);

  cfg.probability_tenths = 0;
  chance_reset(&state);
  EXPECT(chance_on_press(cfg, state, 1000, 0) == CHANCE_MISS);
  EXPECT(state.misses_in_row == 1);

  cfg.probability_tenths = 50;
  chance_reset(&state);
  EXPECT(chance_on_press(cfg, state, 5000, 49) == CHANCE_HIT);
  EXPECT(chance_on_press(cfg, state, 5001, 50) == CHANCE_MISS);

  cfg.lockout_ms = 1000;
  chance_reset(&state);
  EXPECT(chance_on_press(cfg, state, 10000, 0) == CHANCE_HIT);
  EXPECT(chance_on_press(cfg, state, 10500, 0) == CHANCE_LOCKED);
  EXPECT(state.misses_in_row == 0);
  EXPECT(chance_on_press(cfg, state, 11000, 999) == CHANCE_MISS);

  cfg.probability_tenths = 0;
  cfg.pity_after = 3;
  cfg.lockout_ms = 0;
  chance_reset(&state);
  EXPECT(chance_on_press(cfg, state, 1, 0) == CHANCE_MISS);
  EXPECT(chance_on_press(cfg, state, 2, 0) == CHANCE_MISS);
  EXPECT(chance_on_press(cfg, state, 3, 0) == CHANCE_HIT);
  EXPECT(state.misses_in_row == 0);
}

static void test_pick() {
  EXPECT(pick_action(0, -1, 0) == -1);
  EXPECT(pick_action(1, -1, 99) == 0);
  EXPECT(pick_action(3, -1, 5) == 2);
  EXPECT(pick_action(3, 0, 0) == 1);
  EXPECT(pick_action(3, 0, 1) == 2);
  EXPECT(pick_action(3, 2, 0) == 0);
  EXPECT(pick_action(3, 2, 1) == 1);
  bool saw_repeat = false;
  for (uint32_t r = 0; r < 30; r++) {
    if (pick_action(4, 1, r) == 1) {
      saw_repeat = true;
    }
  }
  EXPECT(!saw_repeat);
}

static void expect_packet(const char* path, float value, const char* hex) {
  uint8_t buf[64];
  const size_t n = osc_write_float(buf, sizeof(buf), path, value);
  EXPECT(n == strlen(hex) / 2);
  for (size_t i = 0; hex[i] && hex[i + 1] && i / 2 < n; i += 2) {
    unsigned int byte = 0;
    sscanf(hex + i, "%02x", &byte);
    if (buf[i / 2] != (uint8_t)byte) {
      fprintf(stderr, "OSC byte %zu ist %02x, erwartet %02x\n", i / 2, buf[i / 2], byte);
      failures++;
      return;
    }
  }
}

static void test_osc() {
  expect_packet("/grobhand/hit", 1.0f, "2f67726f6268616e642f6869740000002c6600003f800000");
  expect_packet("/grobhand/hit", 0.0f, "2f67726f6268616e642f6869740000002c66000000000000");
  expect_packet("/ab", 1.0f, "2f6162002c6600003f800000");
  uint8_t buf[8];
  EXPECT(osc_write_float(buf, sizeof(buf), "/grobhand/hit", 1.0f) == 0);
  EXPECT(osc_write_float(buf, sizeof(buf), "grobhand", 1.0f) == 0);
  EXPECT(osc_write_float(buf, sizeof(buf), nullptr, 1.0f) == 0);

  char path[24];
  EXPECT(osc_action_path(path, sizeof(path), "/retro/aktion", 3));
  EXPECT(strcmp(path, "/retro/aktion/3") == 0);
  EXPECT(osc_action_path(path, sizeof(path), "/retro/aktion/", 12));
  EXPECT(strcmp(path, "/retro/aktion/12") == 0);
  EXPECT(!osc_action_path(path, sizeof(path), "retro", 1));
  EXPECT(!osc_action_path(path, sizeof(path), "/retro/aktion", -1));
  EXPECT(!osc_action_path(path, 8, "/retro/aktion", 1));
}

static void test_actions() {
  int ids[8];
  EXPECT(parse_action_ids("", ids, 8) == 0);
  EXPECT(parse_action_ids("12, 15; 12", ids, 8) == 2);
  EXPECT(ids[0] == 12 && ids[1] == 15);
  EXPECT(parse_action_ids("12, Szene", ids, 8) == -1);
  EXPECT(parse_action_ids("1,2,3,4,5,6,7,8,9", ids, 8) == -2);
  char text[32];
  EXPECT(format_action_ids(ids, 0, text, sizeof(text)));
  EXPECT(strcmp(text, "") == 0);
  const int sample[] = {4, 9};
  EXPECT(format_action_ids(sample, 2, text, sizeof(text)));
  EXPECT(strcmp(text, "4,9") == 0);
}

static void test_json() {
  char out[32];
  EXPECT(json_escape("a\"b\\c", out, sizeof(out)));
  EXPECT(strcmp(out, "a\\\"b\\\\c") == 0);
  EXPECT(json_escape("Zeile\n", out, sizeof(out)));
  EXPECT(strcmp(out, "Zeile\\n") == 0);
  EXPECT(!json_escape("zu lang für den Puffer", out, 4));
}

static ShowInput sample_input() {
  ShowInput in{};
  in.probability = "5";
  in.lockout_s = "30";
  in.pity_after = "0";
  in.mode = "function";
  in.host = "192.168.1.50";
  in.port = "9999";
  in.osc_port = "7700";
  in.osc_path = "/grobhand/hit";
  in.actions = "12, 15, 12";
  in.pulse_ms = "200";
  in.qlc_user = "";
  in.qlc_pass = "";
  in.clear_qlc_pass = 0;
  in.led_diag = 1;
  in.led_hit = 0;
  in.led_active_low = 0;
  in.led_wifi = 1;
  in.beep = 1;
  in.beep_passive = 0;
  in.button_nc = 0;
  return in;
}

static void test_settings() {
  Settings settings;
  settings_set_defaults(&settings);
  EXPECT(settings.probability_tenths == 50);
  EXPECT(settings.qlc_port == 9999);
  EXPECT(settings.led_wifi == 1);
  EXPECT(settings.beep == 1);
  EXPECT(settings.beep_passive == 0);
  EXPECT(strcmp(settings.osc_path, "/grobhand/hit") == 0);

  ShowInput in = sample_input();
  in.probability = "8,5";
  in.mode = "pulse";
  in.qlc_pass = "geheim";
  const char* error = nullptr;
  EXPECT(settings_apply_show(&settings, &in, &error));
  EXPECT(settings.probability_tenths == 85);
  EXPECT(settings.mode == MODE_FUNCTION_PULSE);
  EXPECT(settings.led_wifi == 1);
  EXPECT(settings.beep == 1);
  EXPECT(strcmp(settings.actions, "12,15") == 0);
  EXPECT(strcmp(settings.qlc_pass, "geheim") == 0);

  in.qlc_pass = "";
  in.probability = "8.5";
  EXPECT(settings_apply_show(&settings, &in, &error));
  EXPECT(strcmp(settings.qlc_pass, "geheim") == 0);

  in.clear_qlc_pass = 1;
  EXPECT(settings_apply_show(&settings, &in, &error));
  EXPECT(settings.qlc_pass[0] == '\0');

  in.clear_qlc_pass = 0;
  in.probability = "101";
  EXPECT(!settings_apply_show(&settings, &in, &error));
  EXPECT(settings.probability_tenths == 85);

  in = sample_input();
  in.mode = "osc";
  in.osc_path = "hit";
  EXPECT(!settings_apply_show(&settings, &in, &error));

  in = sample_input();
  in.host = "nicht erlaubt";
  EXPECT(!settings_apply_show(&settings, &in, &error));

  EXPECT(settings_apply_wifi(&settings, "ShowNetz", "lampe", 0, &error));
  EXPECT(strcmp(settings.ssid, "ShowNetz") == 0);
  EXPECT(settings_apply_wifi(&settings, "ShowNetz", "", 0, &error));
  EXPECT(strcmp(settings.password, "lampe") == 0);
  EXPECT(settings_apply_wifi(&settings, "", "x", 0, &error));
  EXPECT(settings.ssid[0] == '\0');
  EXPECT(settings.password[0] == '\0');
}

int main() {
  test_chance();
  test_pick();
  test_osc();
  test_actions();
  test_json();
  test_settings();
  if (failures != 0) {
    fprintf(stderr, "%d Prüfungen fehlgeschlagen\n", failures);
    return 1;
  }
  printf("Logiktests in Ordnung\n");
  return 0;
}
