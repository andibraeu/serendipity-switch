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

// Wählt einen Index, gewichtet nach weights. Bei mehr als einem Eintrag nie direkt denselben
// wie zuletzt: dessen Gewicht fällt für diesen Wurf weg, die übrigen behalten ihr Verhältnis.
inline int pick_action(const uint8_t* weights, int count, int last_index, uint32_t rnd) {
  if (count <= 0) {
    return -1;
  }
  if (count == 1) {
    return 0;
  }
  const int skip = (last_index >= 0 && last_index < count) ? last_index : -1;
  uint32_t total = 0;
  for (int i = 0; i < count; i++) {
    if (i != skip) {
      total += weights[i];
    }
  }
  if (total == 0) {
    return -1;
  }
  uint32_t roll = rnd % total;
  for (int i = 0; i < count; i++) {
    if (i == skip) {
      continue;
    }
    if (roll < weights[i]) {
      return i;
    }
    roll -= weights[i];
  }
  return -1;
}
