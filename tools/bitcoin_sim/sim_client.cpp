// Simulator-only feed cache. The renderer is the firmware's real code; the
// native tests exercise the real HTTP client separately, so no sockets here.
#include "BitcoinClient.h"

static BitcoinData g_simData;
static uint32_t g_simRevision = 0;
static uint8_t g_simCurrency = BTC_CURRENCY_THB;

BitcoinData& simBtcData() { return g_simData; }
void simBtcDirty() { g_simRevision++; }

void btcInit(const Settings& s) {
  g_simData = BitcoinData();
  g_simCurrency = s.bitcoin.currency;
  g_simRevision++;
}
void btcService(const Settings&) {}
void btcForceRefresh() {}

const BitcoinData& btcData() { return g_simData; }
const BtcFeedState& btcFeed(uint8_t feed) { return g_simData.feeds[feed]; }
uint32_t btcRevision() { return g_simRevision; }
uint8_t btcCurrency() { return g_simCurrency; }

const char* btcFeedName(uint8_t feed) {
  static const char* const names[] = {"height", "fees", "price", "difficulty", "hashrate", "quote index", "quote"};
  return feed < BTC_FEED_COUNT ? names[feed] : "unknown";
}
const char* btcStageName(BtcStage stage) {
  switch (stage) {
    case BTC_LOW_HEAP: return "low heap";
    case BTC_CONNECT_FAIL: return "connect failed";
    case BTC_HTTP_ERROR: return "HTTP error";
    case BTC_PARSE_ERROR: return "bad response";
    case BTC_OK: return "ok";
    default: return "waiting";
  }
}
