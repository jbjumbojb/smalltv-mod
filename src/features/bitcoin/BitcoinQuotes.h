// BitcoinQuotes.h — a small, offline collection of sourced Satoshi quotes.
#pragma once
#include <Arduino.h>

uint8_t btcQuoteCount();
void btcQuote(uint8_t index, char* text, size_t textCap,
              char* source, size_t sourceCap);
