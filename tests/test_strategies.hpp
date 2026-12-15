#pragma once

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "multi_backtester.hpp"
#include "registry.hpp"
#include "strategy.hpp"

// Shared by the sweep, manager and API tests: a strategy with two whole-number parameters whose result can be worked out
// by hand, and a six-bar data file to run it on.
//
// "scaled_hold": waits `delay` bars (0..3, default 0), then buys `size` units (1..4, default 1) at that bar's close and
// holds to the end. On closes 100, 110, 120, 130, 140, 150 with cash 1000 its final profit is size * (150 - close[delay]),
// i.e. size * (50 - 10 * delay), and it closes no trade (so the number of closed trades is 0).
class ScaledHold : public Strategy
{
public:
    ScaledHold(int size, int delay) : size_(size), delay_(delay) {}

    std::vector<Order> onBar(const Bar&, const Portfolio&) override
    {
        const int bar = seen_++;
        if (bar == delay_)
            return { openOrder(Direction::Long, static_cast<double>(size_)) };
        return {};
    }

private:
    int size_;
    int delay_;
    int seen_{0};
};

inline void registerScaledHold(StrategyRegistry& registry)
{
    StrategyInfo info;
    info.name = "scaled_hold";
    info.description = "test strategy";
    info.params = {{"size", 1, 1, 4, true, "units bought"}, {"delay", 0, 0, 3, true, "bars to wait"}};
    registry.add(info, [](const NamedParams& p)
    {
        return std::make_unique<ScaledHold>(static_cast<int>(p.at("size")), static_cast<int>(p.at("delay")));
    });
}

// "round_trip": buys `size` units (1..4, default 1) on the first bar and sells them on the fourth (bar 3), so it closes exactly
// one trade. On closes 100, 110, ... its profit is size * 30.
class RoundTrip : public Strategy
{
public:
    explicit RoundTrip(int size) : size_(size) {}

    std::vector<Order> onBar(const Bar&, const Portfolio& portfolio) override
    {
        const int bar = seen_++;
        if (bar == 0)
            return { openOrder(Direction::Long, static_cast<double>(size_)) };
        if (bar == 3 && !portfolio.openTrades().empty())
            return { closeOrder(portfolio.openTrades().front().id) };
        return {};
    }

private:
    int size_;
    int seen_{0};
};

inline void registerRoundTrip(StrategyRegistry& registry)
{
    StrategyInfo info;
    info.name = "round_trip";
    info.description = "test strategy";
    info.params = {{"size", 1, 1, 4, true, "units bought"}};
    registry.add(info, [](const NamedParams& p) { return std::make_unique<RoundTrip>(static_cast<int>(p.at("size"))); });
}

// Daily bars in the Stooq layout: `bars` of them from 2020-01-`firstDay` (days 1..9 only), the first close `firstClose` and
// each close `step` more than the last. The default is six bars, closes 100, 110, 120, 130, 140, 150.
inline void writeSixBars(const std::filesystem::path& file, int firstClose = 100, int step = 10, int firstDay = 1, int bars = 6)
{
    std::ofstream out(file);
    out << "<TICKER>,<PER>,<DATE>,<TIME>,<OPEN>,<HIGH>,<LOW>,<CLOSE>,<VOL>,<OPENINT>\n";
    for (int i = 0; i < bars; ++i)
    {
        const int close = firstClose + step * i;
        out << "X,D,2020010" << (firstDay + i) << ",000000," << close << "," << close << "," << close << "," << close << ",0,0\n";
    }
}

// "hold_each" (a multi-asset strategy): after waiting `delay` snapshots (0..3, default 0) it buys `size` units (1..4, default 1)
// of every asset at the close of the first snapshot in which that asset has a bar, and holds to the end. It never closes anything. With a `size` of 1 each asset adds (last close -
// the close on its first bar) to the equity.
class HoldEach : public MultiStrategy
{
public:
    HoldEach(int size, int delay) : size_(size), delay_(delay) {}

    std::vector<Order> onSnapshot(const Snapshot& snapshot, const Portfolio&) override
    {
        std::vector<Order> orders;
        if (seen_++ < delay_)
            return orders;
        if (bought_.size() < snapshot.bars.size())
            bought_.resize(snapshot.bars.size(), false);
        for (std::size_t a = 0; a < snapshot.bars.size(); ++a)
            if (snapshot.bars[a] && !bought_[a])
            {
                bought_[a] = true;
                orders.push_back(openOrder(Direction::Long, static_cast<double>(size_), std::nullopt, std::nullopt, static_cast<int>(a)));
            }
        return orders;
    }

private:
    int size_;
    int delay_;
    int seen_{0};
    std::vector<bool> bought_;
};

inline void registerHoldEach(StrategyRegistry& registry)
{
    StrategyInfo info;
    info.name = "hold_each";
    info.description = "test strategy for several assets";
    info.params = {{"size", 1, 1, 4, true, "units bought of each asset"}, {"delay", 0, 0, 3, true, "snapshots to wait"}};
    registry.addMulti(info, [](const NamedParams& p)
    {
        return std::make_unique<HoldEach>(static_cast<int>(p.at("size")), static_cast<int>(p.at("delay")));
    });
}
