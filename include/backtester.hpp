#pragma once

#include <cstdint>
#include <vector>

#include "bar.hpp"
#include "trade.hpp"
#include "strategy.hpp"

struct BacktestResult
{
    std::vector<double> equityCurve;
    std::vector<ClosedTrade> closedTrades;
    std::vector<Trade> openTrades;
    double finalEquity{};
    std::vector<std::int64_t> timestamps;   // when each equityCurve value was recorded (same length)
};

// costPct: the trading cost of every fill, in percent of the price (see cost.hpp).
BacktestResult runBacktest(const BarSeries& series, Strategy& strategy, double startingCash, double costPct = 0.0);