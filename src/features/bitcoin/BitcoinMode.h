// BitcoinMode.h — Bitcoin block height, fiat price, network health and quotes.
#pragma once
#include "Mode.h"
#include "config.h"

class BitcoinMode : public DisplayMode {
 public:
  const char* id() const override { return "bitcoin"; }
  uint8_t     modeConst() const override { return MODE_BITCOIN; }

  void begin(const Settings& s) override;
  void service(const Settings& s) override;
  void invalidate(const Settings& s) override;
  void wake(const Settings& s) override;
  void nextPage();                        // BTN_ACT_NEXT on button boards

 private:
  void render(const Settings& s);
  uint8_t pageCount(const Settings& s) const;

  uint8_t  curPage_ = 0;
  uint8_t  quoteIndex_ = 0;
  uint32_t lastRotate_ = 0;
  uint32_t lastTimeSlot_ = 0xFFFFFFFF;
  uint32_t lastRevision_ = 0xFFFFFFFF;
  bool     needRender_ = true;
};

extern BitcoinMode g_bitcoinMode;
