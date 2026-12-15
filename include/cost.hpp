#pragma once

#include <cmath>
#include <stdexcept>

// The trading cost: one number, in percent of the price, that stands for commission, slippage and spread together.
// Every fill is that much worse for the trader: buying pays more, selling receives less. 0 means no cost.
inline double priceWithCost(double price, bool buying, double costPct)
{
    const double cost = std::abs(price) * costPct / 100.0;
    return buying ? price + cost : price - cost;
}

// A job's cost must be from 0 up to (not including) 100. Throws std::invalid_argument.
inline void checkCostPct(double costPct)
{
    if (!(costPct >= 0.0 && costPct < 100.0))     // written this way so that NaN is refused too
        throw std::invalid_argument("costPct must be 0 or more and below 100");
}
