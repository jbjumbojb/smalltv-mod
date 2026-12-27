---
title: Bitcoin blockclock
description: Bitcoin block height and halving countdown, BTC/THB or BTC/USD with sats per fiat, fees, hashrate, difficulty adjustment and Satoshi quotes.
---

The Bitcoin mode turns the SmallTV into a compact Bitcoin dashboard. Choose **Display → Mode → Bitcoin blockclock**, or tick **Bitcoin** in the carousel. It is unticked in the carousel by default. The **Bitcoin** tab configures it; no account or API key is needed. The header's local datetime uses SNTP and the timezone under **Display → Clock & night mode**; market data and offline quotes still work while the clock is unsynced.

The screen rotates through four pages:

1. **Blockclock**: the current tip height, the next halving height, the blocks left until it, and progress through the current 210,000-block era.
2. **Price**: one BTC in Thai baht or US dollars, and the inverse as **sats per THB** or **sats per USD**. One BTC is 100,000,000 sats.
3. **Network**: next-block and approximately one-hour fee estimates in sat/vB, the current network hashrate, blocks left until the next difficulty adjustment, its predicted signed percentage, and progress through the retarget period.
4. **Satoshi**: a random quote downloaded as a numbered static JSON file from `satoshi-quote.pages.dev`, with source label. A new file is requested every five minutes. Six locally stored Satoshi Nakamoto quotes remain available as an offline fallback, and the page can be switched off.

The dots at the bottom show the current page. **Show each page (s)** sets the dwell from 3 to 300 seconds (10 by default). On a SmallTV Pro or NM-TV-154, the button's **Next page** action advances these pages when Bitcoin is the standalone mode. In Carousel it keeps its usual meaning and advances to the next feature.

Every page shows local date and time at the upper right, in a form such as `27 DEC 2026 13:24`, with the page name centered below `BITCOIN`. Bitcoin mode starts SNTP when it is enabled standalone or included in Carousel. Until the first sync, the header says `WAITING FOR NTP`; the display then redraws when the minute changes.

## Price currency

**Price currency** selects **THB** (the default) or **USD**. Saving a change starts a fresh fetch.

- THB is the direct BTC/THB last price reported by [Bitkub](https://api.bitkub.com/)'s public v3 market ticker, not a USD price converted at a separate exchange rate.
- USD is the BTC/USD price reported by [mempool.space](https://mempool.space/).
- The inverse is calculated on the device as `100000000 / price` and shown as sats per fiat unit, which is easier to read than a small BTC fraction.

The two currencies use their own public markets, so switching between them is not an FX conversion and small price differences between providers are normal. Only the selected price is fetched.

## Refresh and failures

**Refresh fast data (s)** covers block height, fees and the selected fiat price: 30 to 3600 seconds, 60 by default. Difficulty refreshes at most every 5 minutes and hashrate every 15 minutes; a longer fast interval also lengthens those two. When the Satoshi page is enabled, the quote catalog is checked daily and a new random numbered quote is fetched every 5 minutes.

Requests run one at a time while Bitcoin is on screen. Each feed has its own retry schedule. A failure keeps that feed's last good value and lights the small red status dot; a field with no good value yet shows `--`. HTTP 429 (rate limited) waits at least 5 minutes before trying that feed again. **Refresh data now** in the Bitcoin tab, or `POST /api/refresh`, makes every feed due immediately.

The Bitcoin tab shows each feed's stage, HTTP status and last-success age. The same information is in `bitcoin` in `/api/status`:

```json
"bitcoin":{
  "currency":"THB",
  "feeds":[
    {"name":"height","stage":"ok","error":false,"http":200,"triedAgo":12,"okAgo":12},
    {"name":"fees","stage":"ok","error":false,"http":200,"triedAgo":14,"okAgo":14},
    {"name":"price","stage":"HTTP error","error":true,"http":429,"triedAgo":20,"okAgo":80},
    {"name":"difficulty","stage":"waiting","error":false},
    {"name":"hashrate","stage":"low heap","error":true,"triedAgo":8},
    {"name":"quote index","stage":"ok","error":false,"http":200,"triedAgo":32,"okAgo":32},
    {"name":"quote","stage":"ok","error":false,"http":200,"triedAgo":34,"okAgo":34}
  ]
}
```

`stage` is `waiting`, `ok`, `low heap`, `connect failed`, `HTTP error`, or `bad response`. `http` is omitted when no HTTP exchange happened, and the ages appear only after the corresponding attempt or success.

## Public data sources

| Value | Request |
|---|---|
| Tip height | `GET https://mempool.space/api/blocks/tip/height` |
| Fees | `GET https://mempool.space/api/v1/fees/recommended` (`fastestFee`, `hourFee`) |
| Difficulty | `GET https://mempool.space/api/v1/difficulty-adjustment` (`remainingBlocks`, `progressPercent`, `difficultyChange`) |
| Hashrate | `GET https://mempool.space/api/v1/mining/hashrate/1m` (`currentHashrate`) |
| BTC/THB | `GET https://api.bitkub.com/api/v3/market/ticker?sym=btc_thb` (`last`) |
| BTC/USD | `GET https://mempool.space/api/v1/prices` (`USD`) |
| Quote catalog | `GET https://satoshi-quote.pages.dev/info.json` (`count`, `minId`, `maxId`, `quotePattern`) |
| Satoshi quote | `GET https://satoshi-quote.pages.dev/quotes/<id>.json` (`id`, `quote`, `source`) |

These are public third-party services and their availability and terms can change. mempool.space documents rate limits; keep the default or a slower cadence. The device polls only for its owner while the mode is visible, including its carousel visits. As with the firmware's other HTTPS sources, TLS is encrypted but the certificate is not authenticated.

Responses are parsed as streams with only the required fields retained. The hashrate history is discarded. Bodies are capped at 4 KiB with a 15-second overall deadline, and the ESP8266 heap is checked before every TLS handshake.

The halving countdown uses Bitcoin's fixed 210,000-block interval. At a halving block itself that event is already in the chain, so the page shows the following halving. The difficulty prediction is mempool.space's estimate, not a second estimate made by the device.

## Quote sources

With the Satoshi page enabled, the device first downloads `info.json`, validates the inclusive ID range and `quotes/{id}.json` pattern, then uses the hardware random-number generator to choose a file. Downloaded text must be non-empty printable ASCII, at most 149 characters; source labels must fit 31 characters. A bad response or failed request keeps the last good downloaded quote. If none has been downloaded, the six embedded quotes below rotate as an offline fallback.

- **“We have proposed a system for electronic transactions without relying on trust.”** — [Bitcoin white paper, conclusion](https://bitcoin.org/bitcoin.pdf), 2008.
- **“The root problem with conventional currency is all the trust that's required to make it work.”** — [P2P Foundation, Bitcoin open source implementation of P2P currency (archived)](https://satoshi.nakamotoinstitute.org/posts/p2pfoundation/1/), 2009.
- **“Lost coins only make everyone else's coins worth slightly more. Think of it as a donation to everyone.”** — [Bitcointalk, Dying bitcoins](https://bitcointalk.org/index.php?topic=198.msg1647#msg1647), 2010.
- **“If you don't believe me or don't get it, I don't have time to try to convince you, sorry.”** — [Bitcointalk, Scalability and transaction rate](https://bitcointalk.org/index.php?topic=532.msg6306#msg6306), 2010.
- **“I'm sure that in 20 years there will either be very large transaction volume or no volume.”** — [Bitcointalk, 21 million cap and transaction fees](https://bitcointalk.org/index.php?topic=48.msg329#msg329), 2010.
- **“Writing a description for this thing for general audiences is bloody hard. There's nothing to relate it to.”** — [Bitcointalk](https://bitcointalk.org/index.php?topic=234.msg1976#msg1976), 2010.

## PC screen simulator

The real renderer, calculations and quote table can run on a computer with the same Arduino_GFX drawing code and a 240×240 framebuffer:

```sh
python3 tools/bitcoin_sim/simulate.py --out /tmp/bitcoin-sim
python3 tools/bitcoin_sim/simulate.py --currency USD --out /tmp/bitcoin-sim-usd
```

The scenario checks both currencies, automatic page rotation, two quotes, a seven-digit block height, loading states and a stale price after HTTP 429. It writes individual PNGs, an animated GIF and a contact sheet. Feed values are fixtures; the native tests in `tests/bitcoin/` cover the real HTTP client. TLS, heap limits, physical buttons and panel-specific behaviour still need hardware. See [`tools/bitcoin_sim/README.md`](https://github.com/giovi321/smalltv-mod/tree/main/tools/bitcoin_sim).
