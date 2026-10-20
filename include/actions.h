#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Liest IDs aus "12, 15; 18". Leer ist gültig und ergibt 0.
// Rückgabe: Anzahl, -1 bei einem kaputten Token, -2 wenn mehr als max_out übrig bleiben.
inline int parse_action_ids(const char* text, int* out, int max_out) {
  const char* p = text ? text : "";
  int count = 0;
  while (*p) {
    while (*p == ' ' || *p == ',' || *p == ';' || *p == '\n' || *p == '\r' || *p == '\t') {
      p++;
    }
    if (*p == '\0') {
      break;
    }
    if (*p < '0' || *p > '9') {
      return -1;
    }
    char* end = nullptr;
    const long value = strtol(p, &end, 10);
    if (end == p || value < 0 || value > 1000000L) {
      return -1;
    }
    p = end;
    bool seen = false;
    for (int i = 0; i < count; i++) {
      if (out[i] == (int)value) {
        seen = true;
      }
    }
    if (seen) {
      continue;
    }
    if (count >= max_out) {
      return -2;
    }
    out[count++] = (int)value;
  }
  return count;
}

inline bool format_action_ids(const int* ids, int count, char* dst, size_t cap) {
  if (dst == nullptr || cap == 0) {
    return false;
  }
  size_t used = 0;
  dst[0] = '\0';
  for (int i = 0; i < count; i++) {
    char tmp[16];
    const int n = snprintf(tmp, sizeof(tmp), i == 0 ? "%d" : ",%d", ids[i]);
    if (n < 0 || used + (size_t)n + 1u > cap) {
      dst[0] = '\0';
      return false;
    }
    memcpy(dst + used, tmp, (size_t)n);
    used += (size_t)n;
    dst[used] = '\0';
  }
  return true;
}
