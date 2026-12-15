#pragma once
// =========================================================================
// Real-time prices: Finnhub WebSocket (wss://ws.finnhub.io), free plan.
// Every trade of the subscribed symbols updates the cached quote at once.
// US stocks only trade during market hours (pre/post-market included),
// crypto trades 24/7. The REST quote (1 min) still provides open, previous
// close, etc.
// =========================================================================
void live_start();
bool live_connected();
