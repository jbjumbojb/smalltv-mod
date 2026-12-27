#include "config.h"
#if WITH_BITCOIN
#include "BitcoinMode.h"
#include "BitcoinClient.h"
#include "BitcoinMath.h"
#include "BitcoinQuotes.h"
#include "Clock.h"
#include "Gfx.h"
#include <Arduino_GFX_Library.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

BitcoinMode g_bitcoinMode;

#define BTC_ORANGE gfxTint(0xFC83)  // #f7931a, approximately
#define BTC_TEXT   gfxTint(0xFFFF)
#define BTC_GREY   gfxTint(0xA514)
#define BTC_DIM    gfxTint(0x4208)
#define BTC_CARD   gfxTint(0x2104)
#define BTC_RED    gfxTint(0xF800)

static uint8_t g_pages = 4;

static void textAt(const char* s, int x, int y, uint8_t size, uint16_t color) {
  Arduino_GFX* g = gfxDev();
  g->setTextSize(size);
  g->setTextColor(color);
  g->setCursor(x, y);
  g->print(s);
}

static void centeredIn(const char* s, int x, int w, int y, uint8_t size, uint16_t color) {
  int tx = x + (w - gfxTextW(s, size)) / 2;
  if (tx < x) tx = x;
  textAt(s, tx, y, size, color);
}

static void fitCenter(const char* s, int y, int maxW, uint8_t maxSize, uint16_t color) {
  gfxDrawCentered(s, y, gfxFitSize(s, maxW, maxSize), color);
}

static bool anyError() {
  for (uint8_t i = 0; i < BTC_FEED_COUNT; i++)
    if (btcFeed(i).error) return true;
  return false;
}

static uint32_t currentTimeSlot() {
  struct tm t;
  if (!clockNow(t)) return 0xFFFFFFFFUL;
  // Local calendar + minute: changes for a new minute, a timezone save and DST.
  return ((uint32_t)(t.tm_year * 366 + t.tm_yday) * 1440UL) +
         (uint32_t)t.tm_hour * 60UL + (uint32_t)t.tm_min;
}

static void formatDatetime(char* out, size_t cap) {
  struct tm t;
  if (!clockNow(t)) {
    snprintf(out, cap, "WAITING FOR NTP");
    return;
  }
  if (!strftime(out, cap, "%d %b %Y %H:%M", &t)) {
    snprintf(out, cap, "TIME ERROR");
    return;
  }
  for (char* p = out; *p; p++)
    if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 'a' + 'A');
}

static void header(const char* page) {
  Arduino_GFX* g = gfxDev();
  g->fillRect(0, 0, TFT_WIDTH, 3, BTC_ORANGE);
  textAt("BITCOIN", 8, 11, 2, BTC_ORANGE);
  char datetime[24];
  formatDatetime(datetime, sizeof datetime);
  int w = gfxTextW(datetime, 1);
  textAt(datetime, TFT_WIDTH - w - 8, 15, 1, BTC_GREY);
  fitCenter(page, 30, 180, 1, BTC_ORANGE);
  if (anyError()) g->fillCircle(229, 32, 3, BTC_RED);
}

static void dots(uint8_t current) {
  Arduino_GFX* g = gfxDev();
  int total = g_pages * 12 - 4;
  int x0 = (TFT_WIDTH - total) / 2;
  for (uint8_t i = 0; i < g_pages; i++)
    g->fillCircle(x0 + i * 12 + 2, 226, 2, i == current ? BTC_ORANGE : BTC_DIM);
}

static void progressBar(int y, float pct) {
  if (!isfinite(pct)) return;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  Arduino_GFX* g = gfxDev();
  const int x = 12, w = 216;
  g->fillRoundRect(x, y, w, 7, 3, BTC_DIM);
  int fill = (int)(w * pct / 100.0f);
  if (fill > 0) g->fillRoundRect(x, y, fill, 7, 3, BTC_ORANGE);
}

static void blockPage() {
  const BitcoinData& d = btcData();
  char value[24];
  textAt("CURRENT BLOCK", 12, 43, 1, BTC_GREY);
  if (d.haveHeight) btcFormatU32(d.height, value, sizeof value);
  else strcpy(value, "--");
  fitCenter(value, 59, 228, 4, BTC_TEXT);

  textAt("NEXT HALVING", 12, 111, 1, BTC_GREY);
  if (d.haveHeight) btcFormatU32(btcNextHalving(d.height), value, sizeof value);
  textAt(value, 12, 128, 2, BTC_TEXT);

  textAt("BLOCKS REMAINING", 12, 157, 1, BTC_GREY);
  if (d.haveHeight) btcFormatU32(btcHalvingRemaining(d.height), value, sizeof value);
  textAt(value, 12, 174, 2, BTC_ORANGE);
  if (d.haveHeight) progressBar(204, btcHalvingProgress(d.height));
  else {
    Arduino_GFX* g = gfxDev();
    g->fillRoundRect(12, 204, 216, 7, 3, BTC_DIM);
  }
}

static void pricePage(const Settings& s) {
  const BitcoinData& d = btcData();
  const bool usd = s.bitcoin.currency == BTC_CURRENCY_USD;
  const char* currency = usd ? "USD" : "THB";
  char label[24], value[32];

  snprintf(label, sizeof label, "BTC / %s", currency);
  textAt(label, 12, 43, 2, BTC_GREY);
  if (d.havePrice) btcFormatFiat(d.price, value, sizeof value);
  else strcpy(value, "--");
  fitCenter(value, 70, 228, 4, BTC_TEXT);

  snprintf(label, sizeof label, "%s / BTC", currency);
  textAt(label, 12, 119, 2, BTC_GREY);
  double sats = d.havePrice ? btcSatsPerFiat(d.price) : NAN;
  btcFormatSats(sats, value, sizeof value);
  fitCenter(value, 145, 228, 4, BTC_ORANGE);
  snprintf(label, sizeof label, "SATS PER %s", currency);
  fitCenter(label, 185, 228, 2, BTC_TEXT);

  const BtcFeedState& f = btcFeed(BTC_FEED_PRICE);
  if (f.error) {
    char why[20];
    strncpy_P(why, btcStageName(f.stage), sizeof why - 1);
    why[sizeof why - 1] = 0;
    fitCenter(why, 207, 228, 1, BTC_RED);
  } else {
    fitCenter(usd ? "MEMPOOL.SPACE" : "BITKUB", 207, 228, 1, BTC_GREY);
  }
}

static void feeCard(int x, const char* label, bool have, uint32_t fee, bool orange) {
  Arduino_GFX* g = gfxDev();
  char value[20];
  g->fillRoundRect(x, 41, 106, 62, 7, BTC_CARD);
  centeredIn(label, x, 106, 49, 1, BTC_GREY);
  if (have) btcFormatU32(fee, value, sizeof value);
  else strcpy(value, "--");
  uint8_t size = gfxFitSize(value, 96, 3);
  centeredIn(value, x, 106, 65, size, orange ? BTC_ORANGE : BTC_TEXT);
  centeredIn("sat/vB", x, 106, 91, 1, BTC_GREY);
}

static void networkPage() {
  const BitcoinData& d = btcData();
  feeCard(11, "FAST - NEXT BLOCK", d.haveFees, d.fastFee, true);
  feeCard(123, "SLOW - ABOUT 1H", d.haveFees, d.slowFee, false);

  textAt("NETWORK HASHRATE", 12, 113, 1, BTC_GREY);
  char value[32];
  if (d.haveHashrate) btcFormatHashrate(d.hashrate, value, sizeof value);
  else strcpy(value, "--");
  fitCenter(value, 129, 228, 3, BTC_TEXT);

  textAt("DIFFICULTY ADJUSTMENT", 12, 159, 1, BTC_GREY);
  if (d.haveDifficulty) {
    btcFormatU32(d.diffRemaining, value, sizeof value);
    textAt(value, 12, 176, 2, BTC_TEXT);
    textAt("BLOCKS", 12 + gfxTextW(value, 2) + 6, 184, 1, BTC_GREY);
    btcFormatPercent(d.diffChange, value, sizeof value);
    uint8_t size = gfxFitSize(value, 96, 2);
    textAt(value, TFT_WIDTH - 12 - gfxTextW(value, size), 176, size, BTC_ORANGE);
    progressBar(204, d.diffProgress);
  } else {
    textAt("--", 12, 176, 2, BTC_TEXT);
    Arduino_GFX* g = gfxDev();
    g->fillRoundRect(12, 204, 216, 7, 3, BTC_DIM);
  }
}

// Word-wrap into fixed storage. Returns the number of lines, or maxLines + 1
// when the selected size cannot fit; the caller then tries the smaller font.
static uint8_t wrapQuote(const char* text, uint8_t chars, uint8_t maxLines,
                         char lines[][37]) {
  const char* p = text;
  uint8_t count = 0;
  while (*p) {
    while (*p == ' ') p++;
    if (!*p) break;
    if (count >= maxLines) return maxLines + 1;
    size_t left = strlen(p);
    size_t n = left <= chars ? left : chars;
    if (left > chars) {
      size_t cut = n;
      while (cut && p[cut] != ' ') cut--;
      if (cut) n = cut;
    }
    while (n && p[n - 1] == ' ') n--;
    memcpy(lines[count], p, n);
    lines[count][n] = 0;
    count++;
    p += n;
    while (*p == ' ') p++;
  }
  return count;
}

void BitcoinMode::render(const Settings& s) {
  Arduino_GFX* g = gfxDev();
  if (!g) return;
  g->fillScreen(C_BLACK);
  switch (curPage_) {
    case 0: header("BLOCKCLOCK"); blockPage(); break;
    case 1: header("PRICE"); pricePage(s); break;
    case 2: header("NETWORK"); networkPage(); break;
    default: {
      header("SATOSHI");
      char quote[BTC_QUOTE_TEXT_CAP], source[BTC_QUOTE_SOURCE_CAP];
      const BitcoinData& d = btcData();
      if (d.haveOnlineQuote) {
        strncpy(quote, d.onlineQuote, sizeof quote - 1);
        quote[sizeof quote - 1] = 0;
        strncpy(source, d.onlineSource, sizeof source - 1);
        source[sizeof source - 1] = 0;
      } else {
        btcQuote(quoteIndex_, quote, sizeof quote, source, sizeof source);
      }
      g->fillRoundRect(104, 39, 32, 3, 1, BTC_ORANGE);
      char lines[9][37];
      uint8_t size = 3, chars = 12, maxLines = 6;
      uint8_t n = wrapQuote(quote, chars, maxLines, lines);
      if (n > maxLines) {
        size = 2; chars = 18; maxLines = 9;
        n = wrapQuote(quote, chars, maxLines, lines);
      }
      if (n > maxLines) {
        size = 1; chars = 36; maxLines = 8;
        n = wrapQuote(quote, chars, maxLines, lines);
      }
      if (n > maxLines) n = maxLines;
      int pitch = size == 3 ? 24 : (size == 2 ? 18 : 12);
      int y = size == 3 ? 49 : (size == 2 ? 44 : 58);
      for (uint8_t i = 0; i < n; i++)
        fitCenter(lines[i], y + i * pitch, 228, size, BTC_TEXT);
      fitCenter(source, size == 1 ? 204 : 211, 228, 1, BTC_GREY);
      break;
    }
  }
  dots(curPage_);
}

uint8_t BitcoinMode::pageCount(const Settings& s) const {
  return s.bitcoin.showQuote ? 4 : 3;
}

void BitcoinMode::nextPage() {
  if (!g_pages) return;
  if (curPage_ == 3) quoteIndex_ = (quoteIndex_ + 1) % btcQuoteCount();
  curPage_ = (curPage_ + 1) % g_pages;
  lastRotate_ = millis();
  needRender_ = true;
}

void BitcoinMode::begin(const Settings& s) {
  g_pages = pageCount(s);
  curPage_ = 0;
  lastRotate_ = millis();
  needRender_ = true;
  btcInit(s);
}

void BitcoinMode::invalidate(const Settings& s) {
  g_pages = pageCount(s);
  curPage_ = 0;
  lastRotate_ = millis();
  needRender_ = true;
  btcInit(s);
}

void BitcoinMode::wake(const Settings& s) {
  (void)s;
  lastRotate_ = millis();
  needRender_ = true;
}

void BitcoinMode::service(const Settings& s) {
  g_pages = pageCount(s);
  if (curPage_ >= g_pages) curPage_ = 0;
  if ((uint32_t)(millis() - lastRotate_) >= (uint32_t)s.bitcoin.rotateSec * 1000UL)
    nextPage();
  btcService(s);
  uint32_t timeSlot = currentTimeSlot();
  if (timeSlot != lastTimeSlot_) {
    lastTimeSlot_ = timeSlot;
    needRender_ = true;
  }
  uint32_t revision = btcRevision();
  if (!needRender_ && revision == lastRevision_) return;
  render(s);
  lastRevision_ = revision;
  lastRotate_ = millis();  // a slow fetch cannot consume the new page's visible dwell
  needRender_ = false;
}

#endif  // WITH_BITCOIN
