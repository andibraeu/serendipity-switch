#pragma once

#include <stdio.h>
#include <string.h>

// Schreibt JSON-Textinhalt ohne Anführungszeichen. UTF-8 ab 0x80 bleibt stehen.
inline bool json_escape(const char* in, char* out, size_t cap) {
  if (out == nullptr || cap == 0) {
    return false;
  }
  if (in == nullptr) {
    in = "";
  }
  size_t used = 0;
  for (const unsigned char* p = (const unsigned char*)in; *p; ++p) {
    char tmp[8];
    size_t n = 1;
    if (*p == '"' || *p == '\\') {
      tmp[0] = '\\';
      tmp[1] = (char)*p;
      n = 2;
    } else if (*p == '\n') {
      tmp[0] = '\\';
      tmp[1] = 'n';
      n = 2;
    } else if (*p == '\r') {
      tmp[0] = '\\';
      tmp[1] = 'r';
      n = 2;
    } else if (*p < 0x20) {
      n = (size_t)snprintf(tmp, sizeof(tmp), "\\u%04x", *p);
    } else {
      tmp[0] = (char)*p;
    }
    if (used + n + 1u > cap) {
      out[0] = '\0';
      return false;
    }
    memcpy(out + used, tmp, n);
    used += n;
  }
  out[used] = '\0';
  return true;
}
