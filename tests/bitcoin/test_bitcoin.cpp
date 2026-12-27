// Native checks for the Bitcoin calculations, response parsers and scheduler.
// Build with tests/bitcoin/run.sh; the network is a body supplied by the test.
#define PSTR(s) (s)
#define pgm_read_ptr(p) (*(p))
#define strncpy_P strncpy

#include "features/bitcoin/BitcoinClient.cpp"
#include "features/bitcoin/BitcoinMath.cpp"
#include <LittleFS.h>
#include <cstdio>
#include <cstring>
#include <string>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { \
  std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

uint32_t g_millis = 1000;
WiFiClass WiFi;
MDNSClass MDNS;
UpdateClass Update;
EspClass ESP;
FSClass LittleFS;

uint32_t platformRandom() { return 123456789UL; }  // deterministic native quote selection

static bool tlsReady = true;
bool tlsHeapReady(uint32_t, uint32_t) { return tlsReady; }

struct Body : Stream {
  std::string bytes; size_t pos = 0;
  int read() override { return pos < bytes.size() ? (unsigned char)bytes[pos++] : -1; }
  int peek() override { return pos < bytes.size() ? (unsigned char)bytes[pos] : -1; }
  int available() override { return int(bytes.size() - pos); }
};
static Body body;

struct TrickleClient : WiFiClient {
  int read() override {
    g_millis += 4000;  // a byte every 4 s, slower than the whole-body deadline
    return networkBody() ? networkBody()->read() : -1;
  }
};

static bool parse(uint8_t feed, uint8_t currency, const std::string& json) {
  body.bytes = json; body.pos = 0;
  return parseFeed(feed, currency, body, feed == BTC_FEED_HEIGHT ? (int)json.size() : -1);
}

static bool parseHeightDeclared(const std::string& text, int declared) {
  body.bytes = text; body.pos = 0;
  return parseFeed(BTC_FEED_HEIGHT, BTC_CURRENCY_THB, body, declared);
}

static void serve(const Settings& s, const std::string& json, int status = 200) {
  body.bytes = json; body.pos = 0;
  httpStatus() = status;
  btcService(s);
}

static void testMath() {
  CHECK(btcNextHalving(0) == 210000);
  CHECK(btcHalvingRemaining(0) == 210000);
  CHECK(btcNextHalving(209999) == 210000);
  CHECK(btcHalvingRemaining(209999) == 1);
  CHECK(btcNextHalving(210000) == 420000);
  CHECK(btcHalvingRemaining(210000) == 210000);
  CHECK(btcNextHalving(839999) == 840000);
  CHECK(btcNextHalving(840000) == 1050000);
  CHECK(btcNextHalving(981632) == 1050000);
  CHECK(btcHalvingRemaining(981632) == 68368);
  CHECK(btcHalvingProgress(210000) == 0);
  CHECK(btcHalvingProgress(315000) > 49.99f && btcHalvingProgress(315000) < 50.01f);
  CHECK(btcSatsPerFiat(100000) == 1000);
  CHECK(isnan(btcSatsPerFiat(0)));
  CHECK(isnan(btcSatsPerFiat(NAN)));

  char text[40];
  btcFormatU32(1050000, text, sizeof text); CHECK(!strcmp(text, "1,050,000"));
  btcFormatFiat(1680488.71, text, sizeof text); CHECK(!strcmp(text, "1,680,489"));
  btcFormatFiat(987.654, text, sizeof text); CHECK(!strcmp(text, "987.65"));
  btcFormatSats(59.519, text, sizeof text); CHECK(!strcmp(text, "59.52"));
  btcFormatSats(2024.789, text, sizeof text); CHECK(!strcmp(text, "2,024.79"));
  btcFormatHashrate(8.453247857931932e20, text, sizeof text); CHECK(!strcmp(text, "845.3 EH/s"));
  btcFormatHashrate(1.2e21, text, sizeof text); CHECK(!strcmp(text, "1.20 ZH/s"));
  btcFormatPercent(-6.8562089f, text, sizeof text); CHECK(!strcmp(text, "-6.86%"));
}

static void testParsers() {
  g_data = BitcoinData();
  CHECK(parse(BTC_FEED_HEIGHT, BTC_CURRENCY_THB, "981632\n"));
  CHECK(g_data.haveHeight && g_data.height == 981632);
  CHECK(parse(BTC_FEED_HEIGHT, BTC_CURRENCY_THB, "981633"));  // real endpoint: no newline
  CHECK(g_data.height == 981633);
  CHECK(!parseHeightDeclared("981", 6));                     // truncated: keep the good height
  CHECK(g_data.height == 981633);
  CHECK(!parseHeightDeclared("981634", -1));                 // length is required
  CHECK(g_data.height == 981633);
  CHECK(!parseHeightDeclared("981635\njunk", 10));            // trailing non-whitespace
  CHECK(g_data.height == 981633);
  CHECK(!parse(BTC_FEED_HEIGHT, BTC_CURRENCY_THB, "not a height"));
  CHECK(g_data.height == 981633);  // a bad refresh does not clear good data

  CHECK(parse(BTC_FEED_FEES, BTC_CURRENCY_THB,
      "{\"fastestFee\":2,\"halfHourFee\":1,\"hourFee\":1,\"economyFee\":1,\"minimumFee\":1}"));
  CHECK(g_data.haveFees && g_data.fastFee == 2 && g_data.slowFee == 1);
  CHECK(!parse(BTC_FEED_FEES, BTC_CURRENCY_THB, "{\"fastestFee\":9}"));
  CHECK(g_data.fastFee == 2 && g_data.slowFee == 1);

  CHECK(parse(BTC_FEED_PRICE, BTC_CURRENCY_THB,
      "[{\"symbol\":\"BTC_THB\",\"last\":\"1680488.71\",\"percent_change\":\"0.71\"}]"));
  CHECK(g_data.havePrice && g_data.price > 1680488.7 && g_data.price < 1680488.8);
  CHECK(!parse(BTC_FEED_PRICE, BTC_CURRENCY_THB, "[{\"last\":\"1680488.71junk\"}]"));
  CHECK(g_data.price > 1680488.7);
  CHECK(parse(BTC_FEED_PRICE, BTC_CURRENCY_USD, "{\"time\":1798255812,\"USD\":49399}"));
  CHECK(g_data.price == 49399);
  CHECK(!parse(BTC_FEED_PRICE, BTC_CURRENCY_USD, "{\"EUR\":46187}"));
  CHECK(g_data.price == 49399);

  CHECK(parse(BTC_FEED_DIFFICULTY, BTC_CURRENCY_THB,
      "{\"progressPercent\":92.063492,\"difficultyChange\":-6.856209,"
      "\"remainingBlocks\":160,\"nextRetargetHeight\":981792}"));
  CHECK(g_data.haveDifficulty && g_data.diffRemaining == 160);
  CHECK(g_data.diffProgress > 92.06f && g_data.diffProgress < 92.07f);
  CHECK(g_data.diffChange > -6.86f && g_data.diffChange < -6.85f);
  CHECK(!parse(BTC_FEED_DIFFICULTY, BTC_CURRENCY_THB, "{\"remainingBlocks\":-1}"));
  CHECK(g_data.diffRemaining == 160);

  CHECK(parse(BTC_FEED_HASHRATE, BTC_CURRENCY_THB,
      "{\"hashrates\":[{\"timestamp\":1,\"avgHashrate\":1.0e21}],"
      "\"difficulty\":[{\"height\":979776}],\"currentHashrate\":8.453247857931932e20}"));
  CHECK(g_data.haveHashrate);
  double eh = g_data.hashrate / 1e18;
  CHECK(eh > 845.2 && eh < 845.5);
  CHECK(!parse(BTC_FEED_HASHRATE, BTC_CURRENCY_THB, "{\"currentHashrate\":0}"));
  CHECK(g_data.hashrate / 1e18 > 845.2);

  CHECK(parse(BTC_FEED_QUOTE_INFO, BTC_CURRENCY_THB,
      "{\"version\":1,\"count\":29,\"minId\":1,\"maxId\":29,"
      "\"quotePattern\":\"quotes/{id}.json\",\"quoteMaxChars\":149}"));
  CHECK(g_data.haveQuoteCatalog && g_data.quoteMinId == 1 && g_data.quoteMaxId == 29);
  CHECK(!parse(BTC_FEED_QUOTE_INFO, BTC_CURRENCY_THB,
      "{\"version\":1,\"count\":2,\"minId\":1,\"maxId\":29,"
      "\"quotePattern\":\"quotes/{id}.json\"}"));
  CHECK(g_data.quoteMaxId == 29);
  CHECK(!parse(BTC_FEED_QUOTE_INFO, BTC_CURRENCY_THB,
      "{\"version\":1,\"count\":29,\"minId\":1,\"maxId\":29,"
      "\"quotePattern\":\"other/{id}.json\"}"));

  g_quoteRequestId = 12;
  CHECK(parse(BTC_FEED_QUOTE, BTC_CURRENCY_THB,
      "{\"id\":12,\"quote\":\"A short Satoshi quote.\",\"source\":\"BITCOINTALK - 2010\"}"));
  CHECK(g_data.haveOnlineQuote && g_data.onlineQuoteId == 12);
  CHECK(!strcmp(g_data.onlineQuote, "A short Satoshi quote."));
  CHECK(!strcmp(g_data.onlineSource, "BITCOINTALK - 2010"));
  CHECK(!parse(BTC_FEED_QUOTE, BTC_CURRENCY_THB,
      "{\"id\":13,\"quote\":\"Wrong file\",\"source\":\"BITCOINTALK - 2010\"}"));
  CHECK(!parse(BTC_FEED_QUOTE, BTC_CURRENCY_THB,
      "{\"id\":12,\"quote\":\"Line\\nbreak\",\"source\":\"BITCOINTALK - 2010\"}"));
  CHECK(!parse(BTC_FEED_QUOTE, BTC_CURRENCY_THB,
      std::string("{\"id\":12,\"quote\":\"") + std::string(150, 'x') +
      "\",\"source\":\"BITCOINTALK - 2010\"}"));
  CHECK(!strcmp(g_data.onlineQuote, "A short Satoshi quote."));  // failures keep the good quote
}

static void testBodyDeadline() {
  body.bytes = "{}"; body.pos = 0;
  networkBody() = &body;
  WiFiClient raw;
  raw.setTimeout(20000);
  BtcBody limited(raw, 20000);       // longer than the 15 s whole-body cap
  g_millis += 14000;
  char c;
  CHECK(limited.readBytes(&c, 1) == 1);
  CHECK(raw.timeout() == 1000);      // the next socket wait gets only the remainder
  g_millis += 1001;
  CHECK(limited.readBytes(&c, 1) == 0);

  // Four bytes take 16 s here. A per-byte timeout would accept all five;
  // the absolute deadline must stop after the fourth, whatever was requested.
  body.bytes = "12345"; body.pos = 0;
  TrickleClient trickle;
  trickle.setTimeout(20000);
  BtcBody slow(trickle, 20000);
  char five[5];
  uint32_t started = g_millis;
  CHECK(slow.readBytes(five, sizeof five) == 4);
  CHECK(g_millis - started == 16000);
}

static void testScheduler() {
  Settings s;
  s.setDefaults();
  s.bitcoin.currency = BTC_CURRENCY_THB;
  s.bitcoin.pollSec = 60;
  btcInit(s);
  networkBody() = &body;
  tlsReady = true;
  unsigned requests = httpRequests();

  serve(s, "981632");
  CHECK(httpRequests() == requests + 1 && g_data.height == 981632);
  serve(s, "{\"fastestFee\":2,\"hourFee\":1}");
  CHECK(httpRequests() == requests + 2 && g_data.haveFees);
  serve(s, "[{\"last\":\"1680488.71\"}]");
  CHECK(httpRequests() == requests + 3 && g_data.havePrice);
  serve(s, "{\"progressPercent\":92.0,\"difficultyChange\":-6.8,\"remainingBlocks\":160}");
  CHECK(httpRequests() == requests + 4 && g_data.haveDifficulty);
  serve(s, "{\"currentHashrate\":8.45e20}");
  CHECK(httpRequests() == requests + 5 && g_data.haveHashrate);
  serve(s, "{\"version\":1,\"count\":29,\"minId\":1,\"maxId\":29,"
           "\"quotePattern\":\"quotes/{id}.json\"}");
  CHECK(httpRequests() == requests + 6 && g_data.haveQuoteCatalog);
  // The request ID comes from the hardware RNG (a fixed value in the host shim).
  // serve() runs after the URL is formed, so its body must use that same ID below.
  g_quoteRequestId = g_data.quoteMinId + platformRandom() % g_data.quoteMaxId;
  char quoteJson[240];
  snprintf(quoteJson, sizeof quoteJson,
           "{\"id\":%u,\"quote\":\"Downloaded quote\",\"source\":\"BITCOINTALK - 2010\"}",
           (unsigned)g_quoteRequestId);
  serve(s, quoteJson);
  CHECK(httpRequests() == requests + 7 && g_data.haveOnlineQuote);
  CHECK(!strcmp(g_data.onlineQuote, "Downloaded quote"));
  btcService(s);
  CHECK(httpRequests() == requests + 7);  // nothing due; never a request burst

  CHECK(feedPeriodMs(s, BTC_FEED_HEIGHT) == 60000);
  CHECK(feedPeriodMs(s, BTC_FEED_DIFFICULTY) == 300000);
  CHECK(feedPeriodMs(s, BTC_FEED_HASHRATE) == 900000);
  CHECK(feedPeriodMs(s, BTC_FEED_QUOTE_INFO) == 86400000UL);
  CHECK(feedPeriodMs(s, BTC_FEED_QUOTE) == 300000);
  CHECK(feedUrl(BTC_FEED_QUOTE_INFO, BTC_CURRENCY_THB) ==
        "https://satoshi-quote.pages.dev/info.json");
  CHECK(g_quoteRequestId >= g_data.quoteMinId && g_quoteRequestId <= g_data.quoteMaxId);
  CHECK(feedUrl(BTC_FEED_QUOTE, BTC_CURRENCY_THB).startsWith(
        "https://satoshi-quote.pages.dev/quotes/"));
  CHECK(feedUrl(BTC_FEED_PRICE, BTC_CURRENCY_THB) ==
        "https://api.bitkub.com/api/v3/market/ticker?sym=btc_thb");
  CHECK(feedUrl(BTC_FEED_PRICE, BTC_CURRENCY_USD) ==
        "https://mempool.space/api/v1/prices");

  // A heap refusal is a visible retryable error and makes no network request.
  btcForceRefresh();
  tlsReady = false;
  btcService(s);
  CHECK(httpRequests() == requests + 7);
  CHECK(btcFeed(BTC_FEED_HEIGHT).error);
  CHECK(btcFeed(BTC_FEED_HEIGHT).stage == BTC_LOW_HEAP);
  CHECK(g_data.height == 981632);
  tlsReady = true;

  g_data.feeds[BTC_FEED_FEES].error = true;
  g_data.feeds[BTC_FEED_FEES].http = 429;
  g_data.feeds[BTC_FEED_FEES].fails = 1;
  CHECK(retryMs(s, BTC_FEED_FEES) == 300000);
  g_data.feeds[BTC_FEED_DIFFICULTY].error = true;
  g_data.feeds[BTC_FEED_DIFFICULTY].http = 429;
  g_data.feeds[BTC_FEED_DIFFICULTY].fails = 1;
  CHECK(retryMs(s, BTC_FEED_DIFFICULTY) == 300000);
  g_data.feeds[BTC_FEED_HASHRATE].error = true;
  g_data.feeds[BTC_FEED_HASHRATE].http = 429;
  g_data.feeds[BTC_FEED_HASHRATE].fails = 1;
  CHECK(retryMs(s, BTC_FEED_HASHRATE) == 900000);
  s.bitcoin.pollSec = 600;
  CHECK(retryMs(s, BTC_FEED_FEES) == 600000);

  const unsigned beforeSkip = httpRequests();
  for (uint8_t i = 0; i < BTC_FEED_COUNT; i++)
    g_data.feeds[i].nextTryMs = millis() + 1000000UL;
  g_data.feeds[BTC_FEED_QUOTE_INFO].nextTryMs = millis();
  g_data.feeds[BTC_FEED_QUOTE].nextTryMs = millis();
  s.bitcoin.showQuote = false;
  btcService(s);
  CHECK(httpRequests() == beforeSkip);  // no quote traffic when the page is off

  s.bitcoin.showQuote = true;
  g_data.haveQuoteCatalog = false;
  g_data.feeds[BTC_FEED_QUOTE_INFO].nextTryMs = millis() + 1000000UL;
  btcService(s);
  CHECK(httpRequests() == beforeSkip);  // a quote waits for the catalog range
}

int main() {
  testMath();
  testParsers();
  testBodyDeadline();
  testScheduler();
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
