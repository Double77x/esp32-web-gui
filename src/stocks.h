#pragma once
#include <Arduino.h>
#include "finance.h"

// Stock page, drawn from the cache: logo, price, ranges, analysts, news...
void displayTicker(const StockInfo &s);

// Overview page: every stock of the rotation list on one screen
void displayOverview();
