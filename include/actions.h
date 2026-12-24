#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Liest IDs aus "12, 15; 18". Leer ist gültig und ergibt 0.
// Mehrfach genannte IDs werden zusammengefasst und zählen als Gewicht: "12, 12, 15" ergibt
// ids {12, 15} mit weights {2, 1}, die 12 kommt also doppelt so oft dran.
// Rückgabe: Anzahl verschiedener IDs, -1 bei einem kaputten Token, -2 bei mehr als max_ids
// verschiedenen IDs, -3 bei mehr als max_total Einträgen insgesamt.
inline int parse_action_ids(const char* text, int* ids, uint8_t* weights, int max_ids,
                            int max_total) {
  const char* p = text ? text : "";
  int count = 0;
  int total = 0;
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
    if (++total > max_total) {
      return -3;
    }
    int at = -1;
    for (int i = 0; i < count; i++) {
      if (ids[i] == (int)value) {
        at = i;
      }
    }
    if (at >= 0) {
      weights[at]++;
      continue;
    }
    if (count >= max_ids) {
      return -2;
    }
    ids[count] = (int)value;
    weights[count] = 1;
    count++;
  }
  return count;
}

// Schreibt jede ID so oft hintereinander, wie ihr Gewicht sagt: "12,12,15".
inline bool format_action_ids(const int* ids, const uint8_t* weights, int count, char* dst,
                              size_t cap) {
  if (dst == nullptr || cap == 0) {
    return false;
  }
  size_t used = 0;
  dst[0] = '\0';
  for (int i = 0; i < count; i++) {
    for (int w = 0; w < weights[i]; w++) {
      char tmp[16];
      const int n = snprintf(tmp, sizeof(tmp), used == 0 ? "%d" : ",%d", ids[i]);
      if (n < 0 || used + (size_t)n + 1u > cap) {
        dst[0] = '\0';
        return false;
      }
      memcpy(dst + used, tmp, (size_t)n);
      used += (size_t)n;
      dst[used] = '\0';
    }
  }
  return true;
}
