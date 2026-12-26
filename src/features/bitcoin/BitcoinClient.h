// BitcoinClient.h — scheduled public-feed fetches for the Bitcoin blockclock.
//
// One HTTPS request is made per btcService() call. Each feed keeps its own
// cache, validity, last error and retry schedule, so one provider's outage does
// not erase another feed's good data. Only BitcoinMode calls btcService().
#pragma once
#include "Settings.h"
#include "BitcoinData.h"

void btcInit(const Settings& s);          // settings changed: clear and fetch anew
void btcService(const Settings& s);       // call often while the mode is on screen
void btcForceRefresh();                   // every feed due, backoff reset

const BitcoinData& btcData();
const BtcFeedState& btcFeed(uint8_t feed);
uint32_t btcRevision();                   // changes after every completed attempt
uint8_t btcCurrency();                    // BTC_CURRENCY_* currently cached
const char* btcFeedName(uint8_t feed);     // flash string on the ESP8266
const char* btcStageName(BtcStage stage);  // flash string on the ESP8266
