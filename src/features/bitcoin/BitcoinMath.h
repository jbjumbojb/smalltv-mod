// BitcoinMath.h — pure Bitcoin calculations and display formatting.
// Kept independent of Arduino so the boundary cases run in the native tests.
#pragma once
#include <stddef.h>
#include <stdint.h>

static const uint32_t BTC_HALVING_INTERVAL = 210000UL;
static const double BTC_SATS_PER_BTC = 100000000.0;

uint32_t btcNextHalving(uint32_t height);
uint32_t btcHalvingRemaining(uint32_t height);
float    btcHalvingProgress(uint32_t height);  // 0..100 in the current era
double   btcSatsPerFiat(double fiatPerBtc);    // NAN when no positive price

void btcFormatU32(uint32_t value, char* out, size_t cap);
void btcFormatFiat(double value, char* out, size_t cap);
void btcFormatSats(double value, char* out, size_t cap);
void btcFormatHashrate(double hashesPerSecond, char* out, size_t cap);
void btcFormatPercent(float value, char* out, size_t cap);
