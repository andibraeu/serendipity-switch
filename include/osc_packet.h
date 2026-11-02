#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#error "OSC-Paketbau erwartet Little-Endian (ESP32 und übliche PCs)"
#endif

// Schreibt eine OSC-Nachricht mit einem Float, big-endian auf der Leitung.
// Gibt die Länge zurück oder 0, wenn Pfad oder Puffer nicht taugen.
inline size_t osc_write_float(uint8_t* dst, size_t cap, const char* path, float value) {
  if (dst == nullptr || path == nullptr || path[0] != '/') {
    return 0;
  }
  const size_t raw = strlen(path) + 1u;
  if (raw < 2u) {
    return 0;
  }
  const size_t padded = (raw + 3u) & ~3u;
  const size_t total = padded + 4u + 4u;
  if (total > cap) {
    return 0;
  }
  memset(dst, 0, total);
  memcpy(dst, path, raw);

  dst[padded] = ',';
  dst[padded + 1] = 'f';

  uint32_t bits = 0;
  memcpy(&bits, &value, sizeof(bits));
  dst[padded + 4] = (uint8_t)((bits >> 24) & 0xffu);
  dst[padded + 5] = (uint8_t)((bits >> 16) & 0xffu);
  dst[padded + 6] = (uint8_t)((bits >> 8) & 0xffu);
  dst[padded + 7] = (uint8_t)(bits & 0xffu);
  return total;
}

// Hängt eine Aktions-ID an den Pfad: "/retro/aktion" und 3 ergibt "/retro/aktion/3".
// Gibt false zurück, wenn Basis oder Puffer nicht taugen.
inline bool osc_action_path(char* dst, size_t cap, const char* base, int id) {
  if (dst == nullptr || cap == 0 || base == nullptr || base[0] != '/' || id < 0) {
    return false;
  }
  const size_t len = strlen(base);
  const char* sep = base[len - 1] == '/' ? "" : "/";
  const int n = snprintf(dst, cap, "%s%s%d", base, sep, id);
  return n > 0 && (size_t)n < cap;
}
