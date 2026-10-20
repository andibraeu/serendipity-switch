#pragma once

#include <stdint.h>

// Wahrscheinlichkeit in Zehntelprozent: 50 = 5,0 %, 1000 = 100 %.
struct ChanceConfig {
  uint16_t probability_tenths;
  uint16_t pity_after;
  uint32_t lockout_ms;
};

struct ChanceState {
  uint32_t lockout_until;
  bool lockout_active;
  uint16_t misses_in_row;
  int last_index;
};

enum ChanceResult : uint8_t {
  CHANCE_MISS = 0,
  CHANCE_HIT = 1,
  CHANCE_LOCKED = 2,
};

inline void chance_reset(ChanceState* state) {
  state->lockout_until = 0;
  state->lockout_active = false;
  state->misses_in_row = 0;
  state->last_index = -1;
}

inline bool chance_is_locked(const ChanceState& state, uint32_t now_ms) {
  if (!state.lockout_active) {
    return false;
  }
  return (int32_t)(now_ms - state.lockout_until) < 0;
}

// roll_0_to_999 wird modulo 1000 genommen. esp_random() % 1000 ist hier in Ordnung:
// die Schiefe liegt weit unter dem, was ein Taster in einer Installation merkt.
inline ChanceResult chance_on_press(const ChanceConfig& cfg, ChanceState& state,
                                    uint32_t now_ms, uint32_t roll_0_to_999) {
  if (chance_is_locked(state, now_ms)) {
    return CHANCE_LOCKED;
  }
  state.lockout_active = false;

  const uint32_t roll = roll_0_to_999 % 1000u;
  bool hit = roll < cfg.probability_tenths;
  if (!hit && cfg.pity_after > 0 &&
      (uint32_t)state.misses_in_row + 1u >= cfg.pity_after) {
    hit = true;
  }

  if (hit) {
    state.misses_in_row = 0;
    if (cfg.lockout_ms > 0) {
      state.lockout_until = now_ms + cfg.lockout_ms;
      state.lockout_active = true;
    }
    return CHANCE_HIT;
  }

  if (state.misses_in_row < 65535) {
    state.misses_in_row++;
  }
  return CHANCE_MISS;
}

// Wählt einen Index. Bei mehr als einem Eintrag nicht direkt denselben wie zuletzt.
inline int pick_action(int count, int last_index, uint32_t rnd) {
  if (count <= 0) {
    return -1;
  }
  if (count == 1) {
    return 0;
  }
  if (last_index < 0 || last_index >= count) {
    return (int)(rnd % (uint32_t)count);
  }
  uint32_t choice = rnd % (uint32_t)(count - 1);
  if ((int)choice >= last_index) {
    choice++;
  }
  return (int)choice;
}
