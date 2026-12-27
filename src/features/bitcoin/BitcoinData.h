// BitcoinData.h — fixed-size cache and diagnostics for the Bitcoin blockclock.
#pragma once
#include <stdint.h>

// The independent feeds fail and retry independently. Price is BTC/THB or
// BTC/USD, selected by BtcSettings::currency. Quote metadata supplies the
// inclusive ID range for the static quote files.
enum BtcFeed : uint8_t {
  BTC_FEED_HEIGHT = 0,
  BTC_FEED_FEES,
  BTC_FEED_PRICE,
  BTC_FEED_DIFFICULTY,
  BTC_FEED_HASHRATE,
  BTC_FEED_QUOTE_INFO,
  BTC_FEED_QUOTE,
  BTC_FEED_COUNT
};

enum BtcStage : uint8_t {
  BTC_IDLE = 0,
  BTC_LOW_HEAP,
  BTC_CONNECT_FAIL,
  BTC_HTTP_ERROR,
  BTC_PARSE_ERROR,
  BTC_OK
};

enum {
  BTC_QUOTE_TEXT_CAP = 150,   // 149 characters + NUL, matching the quote page
  BTC_QUOTE_SOURCE_CAP = 32
};

struct BtcFeedState {
  uint32_t nextTryMs = 0;
  uint32_t lastTryMs = 0;
  uint32_t lastOkMs = 0;
  int16_t  http = 0;             // last HTTP status; negative: HTTPClient error
  uint8_t  fails = 0;
  BtcStage stage = BTC_IDLE;
  bool     error = false;
};

struct BitcoinData {
  uint32_t height = 0;
  bool     haveHeight = false;

  uint32_t fastFee = 0;           // sat/vB, next block
  uint32_t slowFee = 0;           // sat/vB, about one hour
  bool     haveFees = false;

  double   price = 0;             // selected fiat units for one BTC
  bool     havePrice = false;

  uint32_t diffRemaining = 0;
  float    diffProgress = 0;      // percent through the retarget period
  float    diffChange = 0;        // predicted adjustment, signed percent
  bool     haveDifficulty = false;

  double   hashrate = 0;          // hashes/second
  bool     haveHashrate = false;

  uint16_t quoteMinId = 1;
  uint16_t quoteMaxId = 0;
  bool     haveQuoteCatalog = false;

  uint16_t onlineQuoteId = 0;
  char     onlineQuote[BTC_QUOTE_TEXT_CAP] = {0};
  char     onlineSource[BTC_QUOTE_SOURCE_CAP] = {0};
  bool     haveOnlineQuote = false;

  BtcFeedState feeds[BTC_FEED_COUNT];
};
