// Bitcoin screen simulator: the firmware's real renderer on a PC.
// Feed values are fixtures; virtual time drives the real page lifecycle.
#include <cstdio>
#include <cstdlib>
#include <string>
#include "LittleFS.h"
#include "ESP8266HTTPClient.h"
#include "Settings.h"
#include "BitcoinMode.h"
#include "BitcoinClient.h"
#include "Clock.h"
#include "Gfx.h"

uint32_t g_fakeMillis = 0;
FakeFs g_fs;
FSClass LittleFS;
FakeHttp g_net;
WiFiClass WiFi;
MDNSClass MDNS;
UpdateClass Update;
EspClass ESP;

bool clockNow(struct tm& out) {
  out = {};
  out.tm_year = 126;  // 2026-12-27 13:24, a deterministic header for screenshots
  out.tm_mon = 11;
  out.tm_mday = 27;
  out.tm_hour = 13;
  out.tm_min = 24;
  out.tm_yday = 360;
  return true;
}

void simGfxBegin();
uint16_t* simFramebuffer();
BitcoinData& simBtcData();
void simBtcDirty();

static std::string g_out;
static unsigned g_frameNo = 0;
static uint64_t g_lastHash = 0;
static FILE* g_timeline = nullptr;

static void capture(const char* label) {
  const uint16_t* fb = simFramebuffer();
  uint64_t h = 1469598103934665603ull;
  for (int i = 0; i < TFT_WIDTH * TFT_HEIGHT; i++) h = (h ^ fb[i]) * 1099511628211ull;
  if (h == g_lastHash) return;
  g_lastHash = h;
  char name[32];
  snprintf(name, sizeof name, "/%04u.rgb565", g_frameNo);
  if (FILE* f = fopen((g_out + name).c_str(), "wb")) {
    fwrite(fb, 2, TFT_WIDTH * TFT_HEIGHT, f);
    fclose(f);
  }
  fprintf(g_timeline, "%u,%u,%s\n", g_frameNo, g_fakeMillis, label);
  g_frameNo++;
}

static void fillFixture(uint32_t height, double price) {
  BitcoinData& d = simBtcData();
  d = BitcoinData();
  d.height = height; d.haveHeight = true;
  d.fastFee = 2; d.slowFee = 1; d.haveFees = true;
  d.price = price; d.havePrice = true;
  d.diffRemaining = 160; d.diffProgress = 92.063492f;
  d.diffChange = -6.856209f; d.haveDifficulty = true;
  d.hashrate = 8.453247857931932e20; d.haveHashrate = true;
  d.quoteMinId = 1; d.quoteMaxId = 29; d.haveQuoteCatalog = true;
  d.onlineQuoteId = 6;
  snprintf(d.onlineQuote, sizeof d.onlineQuote, "%s",
           "Lost coins only make everyone else's coins worth slightly more. Think of it as a donation to everyone.");
  snprintf(d.onlineSource, sizeof d.onlineSource, "BITCOINTALK - 2010");
  d.haveOnlineQuote = true;
  for (uint8_t i = 0; i < BTC_FEED_COUNT; i++) {
    d.feeds[i].stage = BTC_OK;
    d.feeds[i].http = 200;
    d.feeds[i].lastTryMs = d.feeds[i].lastOkMs = g_fakeMillis;
  }
  simBtcDirty();
}

static void show(Settings& s, const char* label) {
  g_bitcoinMode.service(s);
  capture(label);
  g_fakeMillis += 50;
}

static void next(Settings& s, const char* label) {
  g_fakeMillis += 3000;
  g_bitcoinMode.nextPage();
  show(s, label);
}

static void runFor(Settings& s, uint32_t ms, const char* label) {
  uint32_t end = g_fakeMillis + ms;
  while ((int32_t)(g_fakeMillis - end) < 0) {
    show(s, label);
  }
}

int main(int argc, char** argv) {
  if (argc < 4) {
    fprintf(stderr, "usage: %s OUT_DIR THB|USD [rotateSec]\n", argv[0]);
    return 2;
  }
  g_out = argv[1];
  g_timeline = fopen((g_out + "/timeline.csv").c_str(), "w");
  if (!g_timeline) return 1;
  simGfxBegin();

  Settings s;
  s.setDefaults();
  s.mode = MODE_BITCOIN;
  s.bitcoin.currency = std::string(argv[2]) == "USD" ? BTC_CURRENCY_USD : BTC_CURRENCY_THB;
  s.bitcoin.rotateSec = (uint16_t)atoi(argv[3]);
  s.bitcoin.showQuote = true;
  const bool usd = s.bitcoin.currency == BTC_CURRENCY_USD;
  const double price = usd ? 49399.0 : 1680488.71;

  g_bitcoinMode.begin(s);
  fillFixture(981632, price);
  show(s, "blockclock");
  next(s, usd ? "price USD" : "price THB");
  next(s, "network");
  next(s, "Satoshi quote 1");

  // Automatic rotation after the configured dwell, then the next quote on the
  // following visit (quoteIndex_ is advanced when the quote page is left).
  runFor(s, (uint32_t)s.bitcoin.rotateSec * 1000UL + 200UL, "auto rotation");
  next(s, "price again");
  next(s, "network again");
  BitcoinData& quoteData = simBtcData();
  quoteData.onlineQuoteId = 17;
  snprintf(quoteData.onlineQuote, sizeof quoteData.onlineQuote, "I am not Dorian Nakamoto.");
  snprintf(quoteData.onlineSource, sizeof quoteData.onlineSource, "P2P FOUNDATION - 2014");
  simBtcDirty();
  next(s, "Satoshi quote 2");

  // A seven-digit height and its comma grouping at the largest text size.
  g_bitcoinMode.invalidate(s);
  fillFixture(1234567, price);
  show(s, "seven-digit block height");

  // The web-selected other currency, then a stale price kept after HTTP 429.
  s.bitcoin.currency = usd ? BTC_CURRENCY_THB : BTC_CURRENCY_USD;
  g_bitcoinMode.invalidate(s);
  fillFixture(981632, usd ? 1680488.71 : 49399.0);
  next(s, usd ? "price THB" : "price USD");
  BitcoinData& d = simBtcData();
  d.feeds[BTC_FEED_PRICE].error = true;
  d.feeds[BTC_FEED_PRICE].stage = BTC_HTTP_ERROR;
  d.feeds[BTC_FEED_PRICE].http = 429;
  simBtcDirty();
  show(s, "stale price after 429");

  // No good values yet: placeholders, never fabricated zeroes. The quote page
  // still renders offline.
  g_bitcoinMode.invalidate(s);
  show(s, "loading blockclock");
  next(s, "loading price");
  next(s, "loading network");
  next(s, "offline quote");

  fclose(g_timeline);
  return 0;
}
