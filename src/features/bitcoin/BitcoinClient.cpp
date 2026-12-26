#include "config.h"
#if WITH_BITCOIN
#include "BitcoinClient.h"
#include "Platform.h"
#include "WaitingStream.h"
#include "TlsGate.h"
#include <ArduinoJson.h>
#include <ctype.h>
#include <math.h>
#include <memory>
#include <stdlib.h>
#include <string.h>

// All responses are small. The largest, mining/hashrate/1m, is about 2.2 KB;
// its historical arrays are filtered out while streaming and never retained.
static const size_t BTC_BODY_MAX = 4096;
static const uint32_t BTC_BODY_DEADLINE_MS = 15000;
static const uint16_t BTC_TLS_RX = 2048;
static const uint32_t BTC_RETRY_FIRST_MS = 30000;
static const uint32_t BTC_RATE_LIMIT_MS = 300000;

static BitcoinData g_data;
static uint32_t g_revision = 0;
static uint8_t g_currency = BTC_CURRENCY_THB;
static TlsSession g_mempoolSession;
static TlsSession g_bitkubSession;

const BitcoinData& btcData() { return g_data; }
const BtcFeedState& btcFeed(uint8_t feed) { return g_data.feeds[feed]; }
uint32_t btcRevision() { return g_revision; }
uint8_t btcCurrency() { return g_currency; }

static const char N_HEIGHT[] PROGMEM = "height";
static const char N_FEES[] PROGMEM = "fees";
static const char N_PRICE[] PROGMEM = "price";
static const char N_DIFFICULTY[] PROGMEM = "difficulty";
static const char N_HASHRATE[] PROGMEM = "hashrate";
static const char* const kNames[BTC_FEED_COUNT] PROGMEM = {
  N_HEIGHT, N_FEES, N_PRICE, N_DIFFICULTY, N_HASHRATE
};
const char* btcFeedName(uint8_t feed) {
  return feed < BTC_FEED_COUNT ? (const char*)pgm_read_ptr(&kNames[feed]) : PSTR("unknown");
}

static const char ST_IDLE[] PROGMEM = "waiting";
static const char ST_HEAP[] PROGMEM = "low heap";
static const char ST_CONNECT[] PROGMEM = "connect failed";
static const char ST_HTTP[] PROGMEM = "HTTP error";
static const char ST_PARSE[] PROGMEM = "bad response";
static const char ST_OK[] PROGMEM = "ok";
const char* btcStageName(BtcStage stage) {
  switch (stage) {
    case BTC_LOW_HEAP: return ST_HEAP;
    case BTC_CONNECT_FAIL: return ST_CONNECT;
    case BTC_HTTP_ERROR: return ST_HTTP;
    case BTC_PARSE_ERROR: return ST_PARSE;
    case BTC_OK: return ST_OK;
    default: return ST_IDLE;
  }
}

static String feedUrl(uint8_t feed, uint8_t currency) {
  switch (feed) {
    case BTC_FEED_HEIGHT: return F("https://mempool.space/api/blocks/tip/height");
    case BTC_FEED_FEES: return F("https://mempool.space/api/v1/fees/recommended");
    case BTC_FEED_PRICE:
      return currency == BTC_CURRENCY_USD
           ? F("https://mempool.space/api/v1/prices")
           : F("https://api.bitkub.com/api/v3/market/ticker?sym=btc_thb");
    case BTC_FEED_DIFFICULTY: return F("https://mempool.space/api/v1/difficulty-adjustment");
    case BTC_FEED_HASHRATE: return F("https://mempool.space/api/v1/mining/hashrate/1m");
    default: return String();
  }
}

// A response cap and a whole-body deadline in front of WaitingStream. A broken
// or hostile server cannot trickle an unlimited document through the parser.
class BtcBody : public Stream {
 public:
  BtcBody(Client& in, uint32_t httpTimeout)
      : waiting_(in, httpTimeout), client_(in), httpTimeout_(httpTimeout),
        deadline_(millis() + BTC_BODY_DEADLINE_MS) {}
  int available() override {
    int n = waiting_.available();
    return n > (int)remaining_ ? (int)remaining_ : n;
  }
  int read() override {
    if (!remaining_ || !prepareRead()) return -1;
    int c = waiting_.read();
    if (c >= 0) remaining_--;
    return c;
  }
  int peek() override { return remaining_ && prepareRead() ? waiting_.peek() : -1; }
  size_t write(uint8_t) override { return 0; }
  size_t readBytes(char* buffer, size_t length) override {
    // WaitingStream and the ESP8266 core both restart a read timeout after
    // each byte. Delegate one byte at a time so prepareRead() applies the
    // absolute body deadline between bytes too, not just once per chunk.
    size_t n = 0;
    while (n < length && remaining_) {
      if (!prepareRead()) break;
      char c;
      if (waiting_.readBytes(&c, 1) != 1) break;
      buffer[n++] = c;
      remaining_--;
    }
    return n;
  }
 private:
  bool expired() const { return (int32_t)(millis() - deadline_) >= 0; }
  bool prepareRead() {
    if (expired()) return false;
    uint32_t left = deadline_ - millis();
    uint32_t timeout = left < httpTimeout_ ? left : httpTimeout_;
    if (!timeout) timeout = 1;
    waiting_.setTimeout(timeout);   // ESP32's wait between TLS records
    client_.setTimeout(timeout);    // ESP8266's timed readBytes()
    return true;
  }
  WaitingStream waiting_;
  Client& client_;
  uint32_t httpTimeout_;
  size_t remaining_ = BTC_BODY_MAX;
  uint32_t deadline_;
};

// Numbers arrive as JSON numbers except Bitkub's quote fields, which are
// strings. Accept both, but require the whole string to be numeric.
static bool jsonNumber(JsonVariantConst v, double& out) {
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    if (!s || !*s) return false;
    char* end = nullptr;
    out = strtod(s, &end);
    if (end == s) return false;
    while (end && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) end++;
    return end && !*end && isfinite(out);
  }
  if (!v.is<int>() && !v.is<unsigned int>() && !v.is<long>() &&
      !v.is<unsigned long>() && !v.is<long long>() && !v.is<unsigned long long>() &&
      !v.is<float>() && !v.is<double>()) return false;
  out = v.as<double>();
  return isfinite(out);
}

__attribute__((noinline)) static void feedFilter(uint8_t feed, uint8_t currency,
                                                  JsonDocument& filter) {
  switch (feed) {
    case BTC_FEED_FEES:
      filter["fastestFee"] = true;
      filter["hourFee"] = true;
      break;
    case BTC_FEED_PRICE:
      if (currency == BTC_CURRENCY_USD) filter["USD"] = true;
      else filter[0]["last"] = true;
      break;
    case BTC_FEED_DIFFICULTY:
      filter["progressPercent"] = true;
      filter["difficultyChange"] = true;
      filter["remainingBlocks"] = true;
      break;
    case BTC_FEED_HASHRATE:
      filter["currentHashrate"] = true;
      break;
    default: break;  // height is read by parseHeightText(), not as JSON
  }
}

__attribute__((noinline)) static bool feedApply(uint8_t feed, uint8_t currency,
                                                 const JsonDocument& doc) {
  double a, b, c;
  switch (feed) {
    case BTC_FEED_FEES:
      if (!jsonNumber(doc["fastestFee"], a) || !jsonNumber(doc["hourFee"], b) ||
          a < 0 || b < 0 || a > 1000000 || b > 1000000) return false;
      g_data.fastFee = (uint32_t)lround(a);
      g_data.slowFee = (uint32_t)lround(b);
      g_data.haveFees = true;
      return true;
    case BTC_FEED_PRICE: {
      JsonVariantConst v = currency == BTC_CURRENCY_USD
                         ? doc["USD"] : doc[0]["last"];
      if (!jsonNumber(v, a) || a <= 0 || a > 1000000000000.0) return false;
      g_data.price = a;
      g_data.havePrice = true;
      return true;
    }
    case BTC_FEED_DIFFICULTY:
      if (!jsonNumber(doc["remainingBlocks"], a) ||
          !jsonNumber(doc["progressPercent"], b) ||
          !jsonNumber(doc["difficultyChange"], c) ||
          a < 0 || a > 100000 || fabs(c) > 10000) return false;
      g_data.diffRemaining = (uint32_t)lround(a);
      g_data.diffProgress = (float)b;
      g_data.diffChange = (float)c;
      g_data.haveDifficulty = true;
      return true;
    case BTC_FEED_HASHRATE:
      if (!jsonNumber(doc["currentHashrate"], a) || a <= 0 || a > 1e30) return false;
      g_data.hashrate = a;
      g_data.haveHashrate = true;
      return true;
    default: return false;
  }
}

__attribute__((noinline)) static bool parseHeightText(Stream& stream, int expected) {
  // The endpoint sends bare digits with Content-Length and no newline. Read
  // exactly that many bytes: never wait for an extra byte, and never accept a
  // short/truncated body as a valid lower block height.
  if (expected <= 0 || expected > 15) return false;
  char raw[16];
  size_t got = 0;
  while (got < (size_t)expected) {
    size_t n = stream.readBytes(raw + got, (size_t)expected - got);
    if (!n) return false;
    got += n;
  }
  size_t at = 0;
  while (at < got && isspace((unsigned char)raw[at])) at++;
  uint64_t value = 0;
  uint8_t digits = 0;
  while (at < got && isdigit((unsigned char)raw[at])) {
    if (++digits > 10) return false;
    value = value * 10 + (uint8_t)(raw[at++] - '0');
    if (value > 4294967295ULL) return false;
  }
  while (at < got && isspace((unsigned char)raw[at])) at++;
  if (!digits || at != got) return false;
  g_data.height = (uint32_t)value;
  g_data.haveHeight = true;
  return true;
}

__attribute__((noinline)) static bool parseFeed(uint8_t feed, uint8_t currency,
                                                 Stream& stream, int expected = -1) {
  if (feed == BTC_FEED_HEIGHT) return parseHeightText(stream, expected);
  JsonDocument filter;
  feedFilter(feed, currency, filter);
  JsonDocument doc;
  DeserializationError err = deserializeJson(
      doc, stream, DeserializationOption::Filter(filter));
  if (err) return false;
  return feedApply(feed, currency, doc);
}

static bool fetchFeed(const Settings& s, uint8_t feed) {
  BtcFeedState& f = g_data.feeds[feed];
  f.lastTryMs = millis();
  f.http = 0;
  if (!tlsHeapReady(BTC_TLS_RX, TLS_LARGEST_BLOCK)) {
    f.stage = BTC_LOW_HEAP;
    return false;
  }

  TlsSession* session = feed == BTC_FEED_PRICE && g_currency == BTC_CURRENCY_THB
                      ? &g_bitkubSession : &g_mempoolSession;
  std::unique_ptr<NetClient> client(
      platformMakeSecureClient(BTC_TLS_RX, session, 512, /*cheapCiphers=*/false));
  if (!client) { f.stage = BTC_LOW_HEAP; return false; }

  HTTPClient http;
  http.setTimeout(s.httpTimeout);
  http.setReuse(false);
  // The JSON parsers consume the raw stream. HTTP/1.0 avoids chunked framing,
  // which neither core removes from getStream() for this use.
  http.useHTTP10(true);
  if (!http.begin(*client, feedUrl(feed, g_currency))) {
    f.stage = BTC_CONNECT_FAIL;
    return false;
  }
  http.addHeader("Accept", "application/json");
  http.setUserAgent(F(FW_NAME));
  int code = http.GET();
  f.http = code;
  if (code != HTTP_CODE_OK) {
    f.stage = code < 0 ? BTC_CONNECT_FAIL : BTC_HTTP_ERROR;
    http.end();
    return false;
  }

  BtcBody body(http.getStream(), s.httpTimeout);
  bool ok = parseFeed(feed, g_currency, body, http.getSize());
  http.end();
  if (!ok) f.stage = BTC_PARSE_ERROR;
  return ok;
}

static uint32_t feedPeriodMs(const Settings& s, uint8_t feed) {
  uint32_t poll = (uint32_t)s.bitcoin.pollSec * 1000UL;
  if (feed == BTC_FEED_DIFFICULTY) return poll > 300000UL ? poll : 300000UL;
  if (feed == BTC_FEED_HASHRATE) return poll > 900000UL ? poll : 900000UL;
  return poll;
}

static uint32_t retryMs(const Settings& s, uint8_t feed) {
  const BtcFeedState& f = g_data.feeds[feed];
  uint32_t normal = feedPeriodMs(s, feed);
  if (!f.error) return normal;
  if (f.http == 429) return normal > BTC_RATE_LIMIT_MS ? normal : BTC_RATE_LIMIT_MS;
  uint8_t shifts = f.fails ? f.fails - 1 : 0;
  if (shifts > 3) shifts = 3;
  uint32_t retry = BTC_RETRY_FIRST_MS << shifts;
  return retry < normal ? retry : normal;
}

void btcInit(const Settings& s) {
  g_data = BitcoinData();
  g_currency = s.bitcoin.currency == BTC_CURRENCY_USD
             ? BTC_CURRENCY_USD : BTC_CURRENCY_THB;
  g_revision++;
}

void btcForceRefresh() {
  uint32_t now = millis();
  for (uint8_t i = 0; i < BTC_FEED_COUNT; i++) {
    g_data.feeds[i].nextTryMs = now;
    g_data.feeds[i].fails = 0;
  }
}

void btcService(const Settings& s) {
  uint32_t now = millis();
  uint8_t feed = BTC_FEED_COUNT;
  for (uint8_t i = 0; i < BTC_FEED_COUNT; i++) {
    if ((int32_t)(now - g_data.feeds[i].nextTryMs) >= 0) { feed = i; break; }
  }
  if (feed == BTC_FEED_COUNT) return;

  BtcFeedState& f = g_data.feeds[feed];
  bool ok = fetchFeed(s, feed);
  f.error = !ok;
  if (ok) {
    f.stage = BTC_OK;
    f.lastOkMs = millis();
    f.fails = 0;
  } else if (f.fails < 250) {
    f.fails++;
  }
  f.nextTryMs = millis() + retryMs(s, feed);
  g_revision++;
}

#endif  // WITH_BITCOIN
