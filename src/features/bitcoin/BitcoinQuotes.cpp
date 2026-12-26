#include "BitcoinQuotes.h"

// Keep every string in flash on the ESP8266. Sources and links are listed in
// docs/src/content/docs/features/bitcoin.md; the screen uses ASCII only.
static const char Q0[] PROGMEM = "We have proposed a system for electronic transactions without relying on trust.";
static const char S0[] PROGMEM = "BITCOIN WHITE PAPER - 2008";
static const char Q1[] PROGMEM = "The root problem with conventional currency is all the trust that's required to make it work.";
static const char S1[] PROGMEM = "P2P FOUNDATION - 2009";
static const char Q2[] PROGMEM = "Lost coins only make everyone else's coins worth slightly more. Think of it as a donation to everyone.";
static const char S2[] PROGMEM = "BITCOINTALK - 2010";
static const char Q3[] PROGMEM = "If you don't believe me or don't get it, I don't have time to try to convince you, sorry.";
static const char S3[] PROGMEM = "BITCOINTALK - 2010";
static const char Q4[] PROGMEM = "I'm sure that in 20 years there will either be very large transaction volume or no volume.";
static const char S4[] PROGMEM = "BITCOINTALK - 2010";
static const char Q5[] PROGMEM = "Writing a description for this thing for general audiences is bloody hard. There's nothing to relate it to.";
static const char S5[] PROGMEM = "BITCOINTALK - 2010";

static const char* const kText[] PROGMEM = {Q0, Q1, Q2, Q3, Q4, Q5};
static const char* const kSource[] PROGMEM = {S0, S1, S2, S3, S4, S5};

uint8_t btcQuoteCount() { return sizeof(kText) / sizeof(kText[0]); }

static void copyQuote(const char* const* table, uint8_t index, char* out, size_t cap) {
  if (!cap) return;
  const char* p = (const char*)pgm_read_ptr(table + index);
  strncpy_P(out, p, cap - 1);
  out[cap - 1] = 0;
}

void btcQuote(uint8_t index, char* text, size_t textCap,
              char* source, size_t sourceCap) {
  index %= btcQuoteCount();
  copyQuote(kText, index, text, textCap);
  copyQuote(kSource, index, source, sourceCap);
}
