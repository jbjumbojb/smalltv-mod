#include "BitcoinMath.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

uint32_t btcNextHalving(uint32_t height) {
  // At a halving block itself that event is already in the chain: show the
  // next one. Bitcoin heights will not approach uint32_t's overflow boundary.
  return (height / BTC_HALVING_INTERVAL + 1UL) * BTC_HALVING_INTERVAL;
}

uint32_t btcHalvingRemaining(uint32_t height) {
  return btcNextHalving(height) - height;
}

float btcHalvingProgress(uint32_t height) {
  return (float)(height % BTC_HALVING_INTERVAL) * 100.0f /
         (float)BTC_HALVING_INTERVAL;
}

double btcSatsPerFiat(double fiatPerBtc) {
  return fiatPerBtc > 0 && isfinite(fiatPerBtc)
       ? BTC_SATS_PER_BTC / fiatPerBtc : NAN;
}

// Group the integer part of an already rounded ASCII number. A decimal part,
// if present, is copied unchanged. No locale or dynamic allocation.
static void groupNumber(const char* in, char* out, size_t cap) {
  if (!cap) return;
  out[0] = 0;
  const char* dot = strchr(in, '.');
  size_t digits = dot ? (size_t)(dot - in) : strlen(in);
  size_t start = digits && in[0] == '-' ? 1 : 0;
  size_t whole = digits - start;
  size_t commas = whole ? (whole - 1) / 3 : 0;
  size_t tail = dot ? strlen(dot) : 0;
  size_t need = digits + commas + tail;
  if (need >= cap) {
    // The callers provide ample room; still fail closed rather than overflow.
    strncpy(out, in, cap - 1);
    out[cap - 1] = 0;
    return;
  }
  size_t at = 0;
  if (start) out[at++] = '-';
  for (size_t i = 0; i < whole; i++) {
    if (i && (whole - i) % 3 == 0) out[at++] = ',';
    out[at++] = in[start + i];
  }
  if (dot) {
    memcpy(out + at, dot, tail);
    at += tail;
  }
  out[at] = 0;
}

static void formatGrouped(double value, uint8_t decimals, char* out, size_t cap) {
  if (!cap) return;
  if (!isfinite(value)) {
    strncpy(out, "--", cap - 1);
    out[cap - 1] = 0;
    return;
  }
  char raw[40];
  snprintf(raw, sizeof raw, "%.*f", (int)decimals, value);
  groupNumber(raw, out, cap);
}

void btcFormatU32(uint32_t value, char* out, size_t cap) {
  char raw[16];
  snprintf(raw, sizeof raw, "%lu", (unsigned long)value);
  groupNumber(raw, out, cap);
}

void btcFormatFiat(double value, char* out, size_t cap) {
  // The two supported markets normally exceed 1,000 fiat units/BTC. Keep two
  // decimals below that so a testnet or a future denomination stays useful.
  formatGrouped(value, value < 1000 ? 2 : 0, out, cap);
}

void btcFormatSats(double value, char* out, size_t cap) {
  formatGrouped(value, value < 10000 ? 2 : 0, out, cap);
}

void btcFormatHashrate(double hashesPerSecond, char* out, size_t cap) {
  if (!cap) return;
  if (!(hashesPerSecond > 0) || !isfinite(hashesPerSecond)) {
    strncpy(out, "--", cap - 1);
    out[cap - 1] = 0;
    return;
  }
  static const char* const units[] = {"H/s", "kH/s", "MH/s", "GH/s", "TH/s", "PH/s", "EH/s", "ZH/s"};
  double v = hashesPerSecond;
  uint8_t unit = 0;
  while (v >= 1000.0 && unit < 7) { v /= 1000.0; unit++; }
  uint8_t decimals = v >= 100 ? 1 : 2;
  snprintf(out, cap, "%.*f %s", (int)decimals, v, units[unit]);
}

void btcFormatPercent(float value, char* out, size_t cap) {
  if (!cap) return;
  if (!isfinite(value)) {
    strncpy(out, "--", cap - 1);
    out[cap - 1] = 0;
    return;
  }
  snprintf(out, cap, "%+.2f%%", (double)value);
}
