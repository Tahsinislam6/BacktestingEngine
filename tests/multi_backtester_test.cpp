#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "multi_backtester.hpp"

// These tests define how runMultiBacktest() and the multi-asset Portfolio::equity() must behave.
//
// Expected API:
//
//   // include/portfolio.hpp: a second overload, next to equity(double)
//   double Portfolio::equity(const std::vector<double>& marks) const;
//       marks[a] is the price used to value open trades on asset a.
//       A trade whose asset has no entry in marks is valued at its entry price (zero unrealised PnL).
//
//   // include/multi_backtester.hpp
//   class MultiStrategy {
//   public:
//       virtual ~MultiStrategy() = default;
//       virtual std::vector<Order> onSnapshot(const Snapshot& snapshot, const Portfolio& portfolio) = 0;
//   };
//
//   BacktestResult runMultiBacktest(const AlignedData& data, MultiStrategy& strategy, double startingCash);
//       (BacktestResult is the same struct runBacktest returns; the equity curve has one value per snapshot.)
//
// Rules:
//   1. Each snapshot: update the marks, check stops/targets, call the strategy, fill its orders,
//      record equity. Same order of events as the single-asset runBacktest.
//   2. Marks are the LAST KNOWN close of every asset. An asset with no bar today keeps its old mark.
//   3. Stops and targets of a trade are checked against that trade's own asset's bar, and only on
//      snapshots where that asset has a bar. The single-asset rules apply unchanged (low/high hit,
//      gap fills at the open, stop wins over target, never on the snapshot the trade was opened in).
//   4. An Open order fills at the close of its asset's bar in this snapshot (entry time = that bar's
//      timestamp). If the asset has no bar today, or the asset index does not exist, it is ignored.
//   5. A Close order fills at the close of the trade's asset's bar. If that asset has no bar today,
//      it is ignored and the trade stays open. An unknown trade id is ignored.
//   6. Orders are filled in the order the strategy returned them.
//   7. Equity = cash + unrealised PnL of every open trade at its asset's mark. Realised PnL goes to cash.

namespace
{
constexpr double kCash = 10000.0;

Bar makeBar(std::int64_t t, double o, double h, double l, double c)
{
    Bar b;
    b.timestamp = t;
    b.open = o;
    b.high = h;
    b.low = l;
    b.close = c;
    return b;
}

Bar flatBar(std::int64_t t, double price)
{
    return makeBar(t, price, price, price, price);
}

Snapshot snap(std::int64_t t, std::vector<std::optional<Bar>> bars)
{
    Snapshot s;
    s.timestamp = t;
    s.bars = std::move(bars);
    return s;
}

AlignedData makeData(std::size_t assets, std::vector<Snapshot> snapshots)
{
    AlignedData d;
    for (std::size_t i = 0; i < assets; ++i)
        d.symbols.push_back("A" + std::to_string(i));
    d.snapshots = std::move(snapshots);
    return d;
}

// Plays back a fixed list of orders, one list per call, and records what it was shown.
class ScriptedMulti : public MultiStrategy
{
public:
    explicit ScriptedMulti(std::vector<std::vector<Order>> script = {})
        : script_(std::move(script)) {}

    std::vector<Order> onSnapshot(const Snapshot& snapshot, const Portfolio& portfolio) override
    {
        seenTimestamps.push_back(snapshot.timestamp);

        std::vector<bool> present;
        for (const auto& slot : snapshot.bars)
            present.push_back(slot.has_value());
        seenPresent.push_back(present);

        openCounts.push_back(portfolio.openTrades().size());
        equities.push_back(portfolio.equity());

        const std::size_t i = calls++;
        if (i < script_.size())
            return script_[i];
        return {};
    }

    std::size_t calls{0};
    std::vector<std::int64_t> seenTimestamps;
    std::vector<std::vector<bool>> seenPresent;
    std::vector<std::size_t> openCounts;
    std::vector<double> equities;      // portfolio.equity() as the strategy saw it on each call

private:
    std::vector<std::vector<Order>> script_;
};
}

// ---------- Portfolio::equity with one mark per asset ----------

TEST(PortfolioMarksTest, NoTradesIsJustCash)
{
    Portfolio p(kCash);
    const std::vector<double> marks = {100.0, 50.0};

    EXPECT_DOUBLE_EQ(p.equity(marks), kCash);
}

TEST(PortfolioMarksTest, SumsUnrealisedPnlOfEachAsset)
{
    Portfolio p(kCash);
    p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 0);    // +10 at 110
    p.open(Direction::Short, 2, 50, 1, std::nullopt, std::nullopt, 1);    // +10 at 45
    const std::vector<double> marks = {110.0, 45.0};

    EXPECT_DOUBLE_EQ(p.equity(marks), kCash + 10 + 10);
}

TEST(PortfolioMarksTest, MarksOfAssetsWithoutTradesAreIgnored)
{
    Portfolio p(kCash);
    p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 2);
    const std::vector<double> marks = {999.0, 999.0, 110.0};

    EXPECT_DOUBLE_EQ(p.equity(marks), kCash + 10);
}

TEST(PortfolioMarksTest, TradeWithoutAMarkIsValuedAtItsEntryPrice)
{
    Portfolio p(kCash);
    p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 3);
    const std::vector<double> marks = {500.0};   // nothing for asset 3

    EXPECT_DOUBLE_EQ(p.equity(marks), kCash);
}

TEST(PortfolioMarksTest, OneMarkMatchesTheSinglePriceOverload)
{
    Portfolio p(kCash);
    p.open(Direction::Long, 3, 100, 1);
    p.open(Direction::Short, 1, 100, 1);
    const std::vector<double> marks = {107.0};

    EXPECT_DOUBLE_EQ(p.equity(marks), p.equity(107.0));
}

// ---------- Portfolio::setMarks and equity() ----------

TEST(PortfolioMarksTest, EquityWithNoMarksSetIsCashEvenWithOpenTrades)
{
    Portfolio p(kCash);
    p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 0);

    EXPECT_DOUBLE_EQ(p.equity(), kCash);
}

TEST(PortfolioMarksTest, EquityUsesTheMarksThatWereSet)
{
    Portfolio p(kCash);
    p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 0);
    p.open(Direction::Short, 2, 50, 1, std::nullopt, std::nullopt, 1);

    p.setMarks({110.0, 45.0});

    EXPECT_DOUBLE_EQ(p.equity(), kCash + 10 + 10);
}

TEST(PortfolioMarksTest, SetMarksReplacesThePreviousMarks)
{
    Portfolio p(kCash);
    p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 0);

    p.setMarks({110.0});
    p.setMarks({90.0});

    EXPECT_DOUBLE_EQ(p.equity(), kCash - 10);
}

TEST(PortfolioMarksTest, EquityIncludesRealisedPnl)
{
    Portfolio p(kCash);
    int id = p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 0);
    p.close(id, 130, 2, ExitReason::Signal);
    p.setMarks({500.0});

    EXPECT_DOUBLE_EQ(p.equity(), kCash + 30);
}

// ---------- shape of the run ----------

TEST(MultiBacktestTest, NoSnapshotsGivesAnEmptyResult)
{
    ScriptedMulti strategy;

    BacktestResult r = runMultiBacktest(makeData(2, {}), strategy, kCash);

    EXPECT_TRUE(r.equityCurve.empty());
    EXPECT_TRUE(r.closedTrades.empty());
    EXPECT_TRUE(r.openTrades.empty());
    EXPECT_DOUBLE_EQ(r.finalEquity, kCash);
    EXPECT_EQ(strategy.calls, 0u);
}

TEST(MultiBacktestTest, WithoutTradesEquityStaysAtStartingCash)
{
    ScriptedMulti strategy;
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 105), flatBar(2, 40)}),
        snap(3, {flatBar(3, 90), std::nullopt}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.equityCurve.size(), 3u);
    for (double e : r.equityCurve)
        EXPECT_DOUBLE_EQ(e, kCash);
    EXPECT_DOUBLE_EQ(r.finalEquity, kCash);
}

TEST(MultiBacktestTest, StrategyIsCalledOncePerSnapshotInOrder)
{
    ScriptedMulti strategy;
    AlignedData data = makeData(1, {
        snap(10, {flatBar(10, 1)}),
        snap(20, {flatBar(20, 1)}),
        snap(30, {flatBar(30, 1)}),
    });

    runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(strategy.seenTimestamps.size(), 3u);
    EXPECT_EQ(strategy.seenTimestamps[0], 10);
    EXPECT_EQ(strategy.seenTimestamps[1], 20);
    EXPECT_EQ(strategy.seenTimestamps[2], 30);
}

TEST(MultiBacktestTest, StrategySeesWhichAssetsHaveABar)
{
    ScriptedMulti strategy;
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), std::nullopt}),
        snap(2, {std::nullopt, flatBar(2, 50)}),
    });

    runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(strategy.seenPresent.size(), 2u);
    EXPECT_EQ(strategy.seenPresent[0], (std::vector<bool>{true, false}));
    EXPECT_EQ(strategy.seenPresent[1], (std::vector<bool>{false, true}));
}

// ---------- opening ----------

TEST(MultiBacktestTest, OpenOrderFillsAtThatAssetsClose)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 2, std::nullopt, std::nullopt, 1)}});
    AlignedData data = makeData(2, {snap(1, {flatBar(1, 100), flatBar(1, 50)})});

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.openTrades.size(), 1u);
    const Trade& t = r.openTrades[0];
    EXPECT_EQ(t.asset, 1);
    EXPECT_DOUBLE_EQ(t.entryPrice, 50.0);
    EXPECT_DOUBLE_EQ(t.quantity, 2.0);
    EXPECT_EQ(t.entryTime, 1);
}

TEST(MultiBacktestTest, OrderWithoutAssetUsesTheFirstAsset)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1)}});
    AlignedData data = makeData(2, {snap(1, {flatBar(1, 100), flatBar(1, 50)})});

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.openTrades.size(), 1u);
    EXPECT_EQ(r.openTrades[0].asset, 0);
    EXPECT_DOUBLE_EQ(r.openTrades[0].entryPrice, 100.0);
}

TEST(MultiBacktestTest, OpenOrderForAnAssetWithNoBarIsIgnored)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 1)}});
    AlignedData data = makeData(2, {snap(1, {flatBar(1, 100), std::nullopt})});

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    EXPECT_TRUE(r.openTrades.empty());
}

TEST(MultiBacktestTest, OpenOrderForAnUnknownAssetIsIgnored)
{
    ScriptedMulti strategy({{
        openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 5),
        openOrder(Direction::Long, 1, std::nullopt, std::nullopt, -1),
    }});
    AlignedData data = makeData(2, {snap(1, {flatBar(1, 100), flatBar(1, 50)})});

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    EXPECT_TRUE(r.openTrades.empty());
}

TEST(MultiBacktestTest, SeveralOrdersInOneSnapshotAreFilledInOrder)
{
    ScriptedMulti strategy({{
        openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0),
        openOrder(Direction::Short, 1, std::nullopt, std::nullopt, 1),
    }});
    AlignedData data = makeData(2, {snap(1, {flatBar(1, 100), flatBar(1, 50)})});

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.openTrades.size(), 2u);
    EXPECT_EQ(r.openTrades[0].id, 1);
    EXPECT_EQ(r.openTrades[0].asset, 0);
    EXPECT_EQ(r.openTrades[0].direction, Direction::Long);
    EXPECT_EQ(r.openTrades[1].id, 2);
    EXPECT_EQ(r.openTrades[1].asset, 1);
    EXPECT_EQ(r.openTrades[1].direction, Direction::Short);
}

// ---------- closing ----------

TEST(MultiBacktestTest, CloseOrderFillsAtTheTradesAssetClose)
{
    ScriptedMulti strategy({
        {openOrder(Direction::Long, 2, std::nullopt, std::nullopt, 1)},
        {closeOrder(1)},
    });
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 999), flatBar(2, 60)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    EXPECT_TRUE(r.openTrades.empty());
    ASSERT_EQ(r.closedTrades.size(), 1u);
    const ClosedTrade& c = r.closedTrades[0];
    EXPECT_EQ(c.trade.asset, 1);
    EXPECT_DOUBLE_EQ(c.exitPrice, 60.0);
    EXPECT_EQ(c.exitTime, 2);
    EXPECT_EQ(c.reason, ExitReason::Signal);
    EXPECT_DOUBLE_EQ(c.pnl, 20.0);
}

TEST(MultiBacktestTest, CloseOrderIsIgnoredWhileTheAssetHasNoBarAndWorksLater)
{
    ScriptedMulti strategy({
        {openOrder(Direction::Long, 2, std::nullopt, std::nullopt, 1)},
        {closeOrder(1)},     // asset 1 has no bar on snapshot 2
        {closeOrder(1)},     // asset 1 is back on snapshot 3
    });
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 100), std::nullopt}),
        snap(3, {flatBar(3, 100), flatBar(3, 55)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    EXPECT_EQ(strategy.openCounts[2], 1u);   // still open when the strategy ran on snapshot 3
    EXPECT_TRUE(r.openTrades.empty());
    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 55.0);
    EXPECT_EQ(r.closedTrades[0].exitTime, 3);
}

TEST(MultiBacktestTest, CloseOrderForAnUnknownIdIsIgnored)
{
    ScriptedMulti strategy({
        {openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0)},
        {closeOrder(99)},
    });
    AlignedData data = makeData(1, {
        snap(1, {flatBar(1, 100)}),
        snap(2, {flatBar(2, 110)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    EXPECT_EQ(r.openTrades.size(), 1u);
    EXPECT_TRUE(r.closedTrades.empty());
}

// ---------- equity ----------

TEST(MultiBacktestTest, EquitySumsUnrealisedPnlAcrossAssets)
{
    ScriptedMulti strategy({{
        openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0),    // opens at 100
        openOrder(Direction::Short, 2, std::nullopt, std::nullopt, 1),   // opens at 50
    }});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 110), flatBar(2, 45)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.equityCurve.size(), 2u);
    EXPECT_DOUBLE_EQ(r.equityCurve[0], kCash);
    EXPECT_DOUBLE_EQ(r.equityCurve[1], kCash + 10 + 10);
    EXPECT_DOUBLE_EQ(r.finalEquity, kCash + 20);
}

TEST(MultiBacktestTest, AnAssetWithoutABarKeepsItsLastKnownMark)
{
    ScriptedMulti strategy({{
        openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0),
        openOrder(Direction::Short, 2, std::nullopt, std::nullopt, 1),
    }});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 110), flatBar(2, 45)}),
        snap(3, {flatBar(3, 120), std::nullopt}),     // asset 1 stays marked at 45
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.equityCurve.size(), 3u);
    EXPECT_DOUBLE_EQ(r.equityCurve[2], kCash + 20 + 10);
}

TEST(MultiBacktestTest, StrategySeesEquityIncludingOpenPnl)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0)}});
    AlignedData data = makeData(1, {
        snap(1, {flatBar(1, 100)}),
        snap(2, {flatBar(2, 110)}),
        snap(3, {flatBar(3, 95)}),
    });

    runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(strategy.equities.size(), 3u);
    EXPECT_DOUBLE_EQ(strategy.equities[0], kCash);        // nothing open yet when it ran
    EXPECT_DOUBLE_EQ(strategy.equities[1], kCash + 10);   // marked at today's close
    EXPECT_DOUBLE_EQ(strategy.equities[2], kCash - 5);
}

TEST(MultiBacktestTest, StrategyEquityUsesTheLastKnownMarkWhenAnAssetHasNoBar)
{
    ScriptedMulti strategy({{
        openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0),
        openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 1),
    }});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 110), flatBar(2, 60)}),
        snap(3, {flatBar(3, 120), std::nullopt}),
    });

    runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(strategy.equities.size(), 3u);
    EXPECT_DOUBLE_EQ(strategy.equities[1], kCash + 10 + 10);
    EXPECT_DOUBLE_EQ(strategy.equities[2], kCash + 20 + 10);   // asset 1 still marked at 60
}

TEST(MultiBacktestTest, StrategyEquityAlreadyReflectsAStopThatJustHit)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, 95.0, std::nullopt, 0)}});
    AlignedData data = makeData(1, {
        snap(1, {flatBar(1, 100)}),
        snap(2, {makeBar(2, 100, 101, 90, 92)}),     // stop 95 hit, filled at 95
    });

    runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(strategy.equities.size(), 2u);
    EXPECT_DOUBLE_EQ(strategy.equities[1], kCash - 5);   // realised loss, trade already gone
    EXPECT_EQ(strategy.openCounts[1], 0u);
}

TEST(MultiBacktestTest, RealisedPnlGoesToCash)
{
    ScriptedMulti strategy({
        {openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0)},
        {closeOrder(1)},
    });
    AlignedData data = makeData(1, {
        snap(1, {flatBar(1, 100)}),
        snap(2, {flatBar(2, 110)}),
        snap(3, {flatBar(3, 200)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.equityCurve.size(), 3u);
    EXPECT_DOUBLE_EQ(r.equityCurve[1], kCash + 10);
    EXPECT_DOUBLE_EQ(r.equityCurve[2], kCash + 10);   // no open trade, so the later price is irrelevant
    EXPECT_DOUBLE_EQ(r.finalEquity, kCash + 10);
}

// ---------- stops and targets ----------

TEST(MultiBacktestTest, LongStopOnAnAssetHitsAtTheStopPrice)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, 45.0, std::nullopt, 1)}});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 100), makeBar(2, 50, 51, 44, 48)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    const ClosedTrade& c = r.closedTrades[0];
    EXPECT_EQ(c.trade.asset, 1);
    EXPECT_EQ(c.reason, ExitReason::StopLoss);
    EXPECT_DOUBLE_EQ(c.exitPrice, 45.0);
    EXPECT_EQ(c.exitTime, 2);
    EXPECT_TRUE(r.openTrades.empty());
}

TEST(MultiBacktestTest, ShortTakeProfitOnAnAsset)
{
    ScriptedMulti strategy({{openOrder(Direction::Short, 1, std::nullopt, 45.0, 1)}});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 100), makeBar(2, 50, 51, 44, 48)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::TakeProfit);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 45.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].pnl, 5.0);
}

TEST(MultiBacktestTest, GapThroughTheStopFillsAtTheOpen)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, 45.0, std::nullopt, 1)}});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 100), makeBar(2, 40, 42, 38, 41)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 40.0);
}

TEST(MultiBacktestTest, StopWinsWhenStopAndTargetAreBothHit)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, 45.0, 55.0, 1)}});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 100), makeBar(2, 50, 60, 40, 50)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::StopLoss);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 45.0);
}

TEST(MultiBacktestTest, StopsAreNotCheckedOnTheSnapshotTheTradeIsOpenedIn)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, 45.0, std::nullopt, 1)}});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), makeBar(1, 50, 60, 40, 50)}),   // this bar would hit the stop
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    EXPECT_EQ(r.openTrades.size(), 1u);
    EXPECT_TRUE(r.closedTrades.empty());
}

TEST(MultiBacktestTest, AStopOnOneAssetIgnoresTheOtherAssetsBar)
{
    // Asset 1 crashes through 95, but the stop belongs to the asset 0 trade, whose bar is calm.
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, 95.0, std::nullopt, 0)}});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {makeBar(2, 100, 101, 99, 100), makeBar(2, 50, 51, 40, 50)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    EXPECT_EQ(r.openTrades.size(), 1u);
    EXPECT_TRUE(r.closedTrades.empty());
}

TEST(MultiBacktestTest, AStopOnOneAssetLeavesTheOtherAssetsTradeOpen)
{
    ScriptedMulti strategy({{
        openOrder(Direction::Long, 1, 95.0, std::nullopt, 0),
        openOrder(Direction::Long, 1, 45.0, std::nullopt, 1),
    }});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {makeBar(2, 100, 101, 99, 100), makeBar(2, 50, 51, 40, 50)}),
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].trade.asset, 1);
    ASSERT_EQ(r.openTrades.size(), 1u);
    EXPECT_EQ(r.openTrades[0].asset, 0);
}

TEST(MultiBacktestTest, StopsAreNotCheckedWhileTheAssetHasNoBar)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, 45.0, std::nullopt, 1)}});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {makeBar(2, 100, 101, 99, 100), std::nullopt}),      // no bar for asset 1: no check
        snap(3, {flatBar(3, 100), makeBar(3, 50, 51, 40, 45)}),      // asset 1 is back and hits
    });

    BacktestResult r = runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].exitTime, 3);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 45.0);
    EXPECT_DOUBLE_EQ(r.equityCurve[1], kCash);   // marked at the last known close (50), no PnL yet
}

TEST(MultiBacktestTest, StopsAreCheckedBeforeTheStrategyRuns)
{
    ScriptedMulti strategy({{openOrder(Direction::Long, 1, 45.0, std::nullopt, 1)}});
    AlignedData data = makeData(2, {
        snap(1, {flatBar(1, 100), flatBar(1, 50)}),
        snap(2, {flatBar(2, 100), makeBar(2, 50, 51, 44, 48)}),
    });

    runMultiBacktest(data, strategy, kCash);

    ASSERT_EQ(strategy.openCounts.size(), 2u);
    EXPECT_EQ(strategy.openCounts[0], 0u);
    EXPECT_EQ(strategy.openCounts[1], 0u);   // the stop already closed the trade
}

// ---------- one asset behaves like the single-asset backtester ----------

namespace
{
// Script for the single-asset strategy used in the equivalence test.
std::vector<std::vector<Order>> equivalenceScript()
{
    return {
        {openOrder(Direction::Long, 1, 96.0, 110.0)},     // bar 1: long with stop 96, target 110
        {},                                               // bar 2
        {},                                               // bar 3
        {openOrder(Direction::Short, 2)},                 // bar 4: the long was stopped out first
        {closeOrder(2)},                                  // bar 5: close the short
    };
}

class ScriptedSingle : public Strategy
{
public:
    explicit ScriptedSingle(std::vector<std::vector<Order>> script) : script_(std::move(script)) {}

    std::vector<Order> onBar(const Bar&, const Portfolio&) override
    {
        const std::size_t i = calls_++;
        return i < script_.size() ? script_[i] : std::vector<Order>{};
    }

private:
    std::vector<std::vector<Order>> script_;
    std::size_t calls_{0};
};

// Feeds asset 0 of each snapshot to a single-asset strategy.
class OneAssetAdapter : public MultiStrategy
{
public:
    explicit OneAssetAdapter(Strategy& inner) : inner_(inner) {}

    std::vector<Order> onSnapshot(const Snapshot& snapshot, const Portfolio& portfolio) override
    {
        if (!snapshot.bars[0].has_value())
            return {};
        return inner_.onBar(*snapshot.bars[0], portfolio);
    }

private:
    Strategy& inner_;
};
}

TEST(MultiBacktestTest, OneAssetGivesTheSameResultAsTheSingleAssetBacktester)
{
    const std::vector<Bar> bars = {
        flatBar(1, 100),
        makeBar(2, 100, 102, 99, 101),
        makeBar(3, 101, 103, 100, 102),
        makeBar(4, 102, 104, 94, 95),      // low 94 <= stop 96: the long is stopped at 96
        flatBar(5, 98),
    };

    BarSeries series;
    series.bars = bars;

    AlignedData data = makeData(1, {});
    for (const Bar& b : bars)
        data.snapshots.push_back(snap(b.timestamp, {b}));

    ScriptedSingle singleStrategy(equivalenceScript());
    BacktestResult single = runBacktest(series, singleStrategy, kCash);

    ScriptedSingle innerStrategy(equivalenceScript());
    OneAssetAdapter adapter(innerStrategy);
    BacktestResult multi = runMultiBacktest(data, adapter, kCash);

    ASSERT_EQ(multi.equityCurve.size(), single.equityCurve.size());
    for (std::size_t i = 0; i < single.equityCurve.size(); ++i)
        EXPECT_DOUBLE_EQ(multi.equityCurve[i], single.equityCurve[i]) << "bar " << i;

    EXPECT_DOUBLE_EQ(multi.finalEquity, single.finalEquity);
    EXPECT_EQ(multi.openTrades.size(), single.openTrades.size());

    ASSERT_EQ(multi.closedTrades.size(), single.closedTrades.size());
    for (std::size_t i = 0; i < single.closedTrades.size(); ++i)
    {
        EXPECT_EQ(multi.closedTrades[i].reason, single.closedTrades[i].reason) << "trade " << i;
        EXPECT_DOUBLE_EQ(multi.closedTrades[i].exitPrice, single.closedTrades[i].exitPrice) << "trade " << i;
        EXPECT_DOUBLE_EQ(multi.closedTrades[i].pnl, single.closedTrades[i].pnl) << "trade " << i;
        EXPECT_EQ(multi.closedTrades[i].exitTime, single.closedTrades[i].exitTime) << "trade " << i;
    }

    // Sanity: the scenario really exercised a stop and a signal close.
    ASSERT_EQ(single.closedTrades.size(), 2u);
    EXPECT_EQ(single.closedTrades[0].reason, ExitReason::StopLoss);
    EXPECT_EQ(single.closedTrades[1].reason, ExitReason::Signal);
}

// ---------- spreads ----------
//
//   BacktestResult runMultiBacktest(data, strategy, cash, const std::vector<double>& spreads = {});
//   spreads[a] is asset a's full spread in price units (missing entries and an empty list mean 0).
//   Every fill is at the close, worse by half the spread: buying (open long, close short) pays +half,
//   selling (open short, close long) gets -half. Stop and target exits are worse by half too.
//   Open trades are still valued at the plain close.

TEST(SpreadTest, ALongPaysHalfTheSpreadOnEntryAndOnExit)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 110)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0)}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0});

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.entryPrice, 101.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 109.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].pnl, 8.0);
    EXPECT_DOUBLE_EQ(r.finalEquity, kCash + 8.0);
}

TEST(SpreadTest, AShortIsTheMirrorImage)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 90)})});
    ScriptedMulti s({{openOrder(Direction::Short, 1, std::nullopt, std::nullopt, 0)}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0});

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.entryPrice, 99.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 91.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].pnl, 8.0);
}

TEST(SpreadTest, ARoundTripAtAFlatPriceLosesExactlyOneSpreadTimesQuantity)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 100)})});
    ScriptedMulti s({{openOrder(Direction::Long, 5, std::nullopt, std::nullopt, 0)}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {0.4});

    EXPECT_NEAR(r.closedTrades[0].pnl, -0.4 * 5, 1e-12);
}

TEST(SpreadTest, EmptyOrZeroSpreadsChangeNothing)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 110)})});
    const std::vector<std::vector<Order>> script = {{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0)}, {closeOrder(1)}};

    ScriptedMulti a(script), b(script), c(script);
    const BacktestResult plain = runMultiBacktest(d, a, kCash);
    const BacktestResult empty = runMultiBacktest(d, b, kCash, {});
    const BacktestResult zero = runMultiBacktest(d, c, kCash, {0.0});

    EXPECT_DOUBLE_EQ(plain.closedTrades[0].pnl, 10.0);
    EXPECT_DOUBLE_EQ(empty.closedTrades[0].pnl, 10.0);
    EXPECT_DOUBLE_EQ(zero.closedTrades[0].pnl, 10.0);
}

TEST(SpreadTest, EachAssetUsesItsOwnSpread)
{
    const AlignedData d = makeData(2, {snap(1, {flatBar(1, 100), flatBar(1, 50)}),
                                       snap(2, {flatBar(2, 100), flatBar(2, 50)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0),
                      openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 1)},
                     {closeOrder(1), closeOrder(2)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0, 0.5});

    ASSERT_EQ(r.closedTrades.size(), 2u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].pnl, -2.0);    // asset 0
    EXPECT_DOUBLE_EQ(r.closedTrades[1].pnl, -0.5);    // asset 1
}

TEST(SpreadTest, AssetsBeyondTheListCostNothing)
{
    const AlignedData d = makeData(2, {snap(1, {flatBar(1, 100), flatBar(1, 50)}),
                                       snap(2, {flatBar(2, 100), flatBar(2, 50)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 1)}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0});

    EXPECT_DOUBLE_EQ(r.closedTrades[0].pnl, 0.0);
}

TEST(SpreadTest, OpenTradesAreValuedAtThePlainCloseSoTheEntryCostShowsAtOnce)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0});

    ASSERT_EQ(r.openTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.openTrades[0].entryPrice, 101.0);
    EXPECT_DOUBLE_EQ(r.equityCurve[0], kCash - 1.0);
}

TEST(SpreadTest, AFlipPaysFourHalfSpreadsInTotal)
{
    // long, then close + short on the same snapshot, then close; the price never moves
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 100)}), snap(3, {flatBar(3, 100)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0)},
                     {closeOrder(1), openOrder(Direction::Short, 1, std::nullopt, std::nullopt, 0)},
                     {closeOrder(2)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0});

    EXPECT_DOUBLE_EQ(r.finalEquity, kCash - 4.0);
}

TEST(SpreadTest, StopLossExitsAreWorseByHalfASpreadToo)
{
    // long from 100 (fills 101); stop at 95 is hit on the next bar, which opens above it
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {makeBar(2, 99, 99, 90, 92)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, 95.0, std::nullopt, 0)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0});

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::StopLoss);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 94.0);   // 95 - half spread
}

TEST(SpreadTest, TakeProfitExitsOfAShortAreWorseByHalfASpreadToo)
{
    // short from 100 (fills 99); target at 90 is hit on the next bar
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {makeBar(2, 99, 99, 88, 89)})});
    ScriptedMulti s({{openOrder(Direction::Short, 1, std::nullopt, 90.0, 0)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0});

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::TakeProfit);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 91.0);   // 90 + half spread
}

// ---------- the reason of a close order ----------

TEST(CloseReasonTest, ACloseOrderGivesItsReasonToTheClosedTrade)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 100)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0)}, {closeOrder(1, ExitReason::Breakeven)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::Breakeven);
}

TEST(CloseReasonTest, ADefaultCloseOrderIsASignalExit)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 100)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, std::nullopt, std::nullopt, 0)}, {closeOrder(1)}});

    EXPECT_EQ(runMultiBacktest(d, s, kCash).closedTrades[0].reason, ExitReason::Signal);
}

// ---------- moving a stop ----------
//   A MoveStop order sets a new stop on an open trade (and the reason a hit of it is recorded as). It is filled
//   after the stops were checked, so the new stop is first tested on the NEXT snapshot, with the usual rules:
//   a long is stopped when the low reaches it, at the stop price or at the open if the bar gaps through it.

TEST(MoveStopTest, TheMovedStopIsTheOneThatIsHit)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {makeBar(2, 100, 103, 99.8, 102)}),
                                       snap(3, {makeBar(3, 101, 101.5, 99.5, 100.2)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, 90.0, std::nullopt, 0)}, {moveStopOrder(1, 100.0, ExitReason::Breakeven)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    const ClosedTrade& c = r.closedTrades[0];
    EXPECT_EQ(c.reason, ExitReason::Breakeven);
    EXPECT_DOUBLE_EQ(c.exitPrice, 100.0);
    EXPECT_EQ(c.exitTime, 3);
    EXPECT_DOUBLE_EQ(c.pnl, 0.0);
    EXPECT_DOUBLE_EQ(*c.trade.stopLoss, 100.0);
    EXPECT_DOUBLE_EQ(*c.trade.initialStop, 90.0);
}

TEST(MoveStopTest, AGapThroughTheMovedStopFillsAtTheOpen)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {makeBar(2, 100, 103, 99.8, 102)}),
                                       snap(3, {makeBar(3, 98, 99, 97, 98.5)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, 90.0, std::nullopt, 0)}, {moveStopOrder(1, 100.0, ExitReason::Trailing)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::Trailing);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 98.0);
}

TEST(MoveStopTest, AShortStopMovesDownAndIsHitFromBelow)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {makeBar(2, 100, 100.5, 97, 98)}),
                                       snap(3, {makeBar(3, 99, 100.5, 98.5, 99.5)})});
    ScriptedMulti s({{openOrder(Direction::Short, 1, 110.0, std::nullopt, 0)}, {moveStopOrder(1, 100.0, ExitReason::Trailing)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::Trailing);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 100.0);       // the stop, not the gap-free bar's high of 100.5
}

TEST(MoveStopTest, TheOldStopNoLongerApplies)
{
    // the stop starts at 90 and is moved up to 100; a bar that trades down to 95 hits the new stop, not nothing
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {makeBar(2, 100, 103, 99.8, 102)}),
                                       snap(3, {makeBar(3, 101, 101, 95, 96)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, 90.0, std::nullopt, 0)}, {moveStopOrder(1, 100.0, ExitReason::Breakeven)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 100.0);
}

TEST(MoveStopTest, AMovedStopIsNotCheckedOnTheSnapshotItWasMovedIn)
{
    // snapshot 2's bar already traded down to 95, below the stop of 99 that is set at its close: the trade stays open;
    // the next bar stays above 99, so it still stays
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {makeBar(2, 100, 103, 95, 102)}),
                                       snap(3, {makeBar(3, 101, 103, 100, 102)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, 90.0, std::nullopt, 0)}, {moveStopOrder(1, 99.0, ExitReason::Trailing)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    EXPECT_TRUE(r.closedTrades.empty());
    ASSERT_EQ(r.openTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(*r.openTrades[0].stopLoss, 99.0);
}

TEST(MoveStopTest, TheExitOfAMovedStopPaysHalfTheSpread)
{
    // long from 100 (fills 101 with a spread of 2); the stop moved to 100 is hit and sells at 100 - 1
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {makeBar(2, 101, 103, 100.5, 102)}),
                                       snap(3, {makeBar(3, 101, 101, 99.5, 100)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, 90.0, std::nullopt, 0)}, {moveStopOrder(1, 100.0, ExitReason::Breakeven)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0});

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 99.0);
}

TEST(MoveStopTest, AnUnknownIdIsIgnored)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 100)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, 90.0, std::nullopt, 0)}, {moveStopOrder(99, 100.0, ExitReason::Breakeven)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.openTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(*r.openTrades[0].stopLoss, 90.0);
}

TEST(MoveStopTest, TheTargetOfTheTradeIsUntouched)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {makeBar(2, 100, 101, 99.8, 100.5)}),
                                       snap(3, {makeBar(3, 100.5, 106, 100.2, 105)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, 90.0, 105.0, 0)}, {moveStopOrder(1, 100.0, ExitReason::Breakeven)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::TakeProfit);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 105.0);
}

TEST(MoveStopTest, ACloseOrderAfterAMoveStillUsesItsOwnReason)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 101)}), snap(3, {flatBar(3, 102)})});
    ScriptedMulti s({{openOrder(Direction::Long, 1, 90.0, std::nullopt, 0)}, {moveStopOrder(1, 100.0, ExitReason::Breakeven)},
                     {closeOrder(1, ExitReason::Signal)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::Signal);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 102.0);
}

// ---------- asset names ----------

TEST(SetSymbolsTest, TheStrategyIsToldTheAssetNamesBeforeTheFirstSnapshot)
{
    class Recorder : public MultiStrategy
    {
    public:
        void setSymbols(const std::vector<std::string>& s) override { symbols = s; callsBefore = calls; ++symbolCalls; }
        std::vector<Order> onSnapshot(const Snapshot&, const Portfolio&) override { ++calls; return {}; }
        std::vector<std::string> symbols;
        int calls{0}, callsBefore{-1}, symbolCalls{0};
    };

    const AlignedData d = makeData(2, {snap(1, {flatBar(1, 100), flatBar(1, 50)}), snap(2, {flatBar(2, 100), flatBar(2, 50)})});
    Recorder r;
    runMultiBacktest(d, r, kCash);

    EXPECT_EQ(r.symbols, d.symbols);
    EXPECT_EQ(r.symbolCalls, 1);
    EXPECT_EQ(r.callsBefore, 0);
    EXPECT_EQ(r.calls, 2);
}

// ---------- swap (financing) ----------
// A schedule gives, for every asset and snapshot, the annual rate difference (base - quote) in percent, and a markup.
// For every snapshot after the first, each trade that was open at the end of the previous one pays or earns the nights in
// between: quantity * the PREVIOUS close * (+-difference - markup) / 100 / 365, per calendar night (the gap between the
// two snapshots, rounded to whole days: a weekend is 3 nights), using the difference in force at the previous snapshot.
// Swap is part of the trade's result (pnl, equity, R). No schedule, or an inactive one, changes nothing.

namespace
{
constexpr std::int64_t kSwapDay = kTimestampUnitsPerDay;

AlignedData swapData(const std::vector<int>& days, const std::vector<double>& closes, const std::string& symbol = "EURUSD")
{
    AlignedData d;
    d.symbols = {symbol};
    for (std::size_t i = 0; i < days.size(); ++i)
    {
        const std::int64_t t = static_cast<std::int64_t>(days[i]) * kSwapDay;
        d.snapshots.push_back(snap(t, {flatBar(t, closes[i])}));
    }
    return d;
}

SwapSchedule scheduleOf(std::vector<double> differences, double markup = 0.0)
{
    SwapSchedule s;
    s.differentialPct = {std::move(differences)};
    s.markupPct = markup;
    return s;
}

double night(double quantity, double price, double signedDifference) { return quantity * price * signedDifference / 100.0 / 365.0; }
}

TEST(SwapBacktestTest, ALongHeldForThreeNightsEarnsThreeNights)
{
    const AlignedData d = swapData({0, 1, 2, 3}, {1.2, 1.2, 1.2, 1.2});
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000)}, {}, {}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({2, 2, 2, 2}));

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_NEAR(r.closedTrades[0].trade.swap, 3 * night(1000, 1.2, 2.0), 1e-12);
    EXPECT_NEAR(r.closedTrades[0].pnl, 3 * night(1000, 1.2, 2.0), 1e-12);          // the price did not move
    EXPECT_NEAR(r.finalEquity, kCash + 3 * night(1000, 1.2, 2.0), 1e-9);
}

TEST(SwapBacktestTest, TheEquityCurveGrowsOneNightAtATime)
{
    const AlignedData d = swapData({0, 1, 2, 3}, {1.2, 1.2, 1.2, 1.2});
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({2, 2, 2, 2}));

    ASSERT_EQ(r.equityCurve.size(), 4u);
    for (std::size_t i = 0; i < 4; ++i)
        EXPECT_NEAR(r.equityCurve[i], kCash + static_cast<double>(i) * night(1000, 1.2, 2.0), 1e-9) << i;
    ASSERT_EQ(r.openTrades.size(), 1u);
    EXPECT_NEAR(r.openTrades[0].swap, 3 * night(1000, 1.2, 2.0), 1e-12);
}

TEST(SwapBacktestTest, AShortPaysWhatALongEarns)
{
    const AlignedData d = swapData({0, 1, 2}, {1.2, 1.2, 1.2});
    ScriptedMulti strategy({{openOrder(Direction::Short, 1000)}, {}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({2, 2, 2}));

    EXPECT_NEAR(r.closedTrades[0].trade.swap, -2 * night(1000, 1.2, 2.0), 1e-12);
}

TEST(SwapBacktestTest, AWeekendCountsThreeNights)
{
    // Friday (day 4) to Monday (day 7): the gap is three days
    const AlignedData d = swapData({4, 7}, {1.2, 1.2});
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000)}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({2, 2}));

    EXPECT_NEAR(r.closedTrades[0].trade.swap, 3 * night(1000, 1.2, 2.0), 1e-12);
}

TEST(SwapBacktestTest, AnHourMoreOrLessAcrossTheClockChangeStillCountsWholeNights)
{
    // the daily close is an hour earlier or later when the clocks change: 23 and 25 hours are one night each
    AlignedData d;
    d.symbols = {"EURUSD"};
    const std::int64_t hour = 3600LL * 1000;
    const std::int64_t t0 = 100 * kSwapDay + 22 * hour, t1 = t0 + 23 * hour, t2 = t1 + 25 * hour;
    for (std::int64_t t : {t0, t1, t2})
        d.snapshots.push_back(snap(t, {flatBar(t, 1.2)}));
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000)}, {}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({2, 2, 2}));

    EXPECT_NEAR(r.closedTrades[0].trade.swap, 2 * night(1000, 1.2, 2.0), 1e-12);
}

TEST(SwapBacktestTest, TheNotionalIsThePreviousClose)
{
    const AlignedData d = swapData({0, 1, 2}, {1.2, 1.5, 1.8});
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000)}, {}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({2, 2, 2}));

    // night 1 is worth the day-0 close 1.2, night 2 the day-1 close 1.5
    EXPECT_NEAR(r.closedTrades[0].trade.swap, night(1000, 1.2, 2.0) + night(1000, 1.5, 2.0), 1e-12);
}

TEST(SwapBacktestTest, EachNightUsesTheDifferenceInForceAtTheStartOfIt)
{
    const AlignedData d = swapData({0, 1, 2, 3}, {1.2, 1.2, 1.2, 1.2});
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000)}, {}, {}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({2, 4, 8, 16}));

    // night 1 uses the value at snapshot 0 (2), night 2 snapshot 1 (4), night 3 snapshot 2 (8); the 16 is never used
    EXPECT_NEAR(r.closedTrades[0].trade.swap, night(1000, 1.2, 2.0) + night(1000, 1.2, 4.0) + night(1000, 1.2, 8.0), 1e-12);
}

TEST(SwapBacktestTest, TheMarkupIsPaidByBothDirections)
{
    const AlignedData d = swapData({0, 1, 2}, {1.2, 1.2, 1.2});
    ScriptedMulti longs({{openOrder(Direction::Long, 1000)}, {}, {closeOrder(1)}});
    ScriptedMulti shorts({{openOrder(Direction::Short, 1000)}, {}, {closeOrder(1)}});

    const BacktestResult l = runMultiBacktest(d, longs, kCash, {}, scheduleOf({2, 2, 2}, 0.5));
    const BacktestResult s = runMultiBacktest(d, shorts, kCash, {}, scheduleOf({2, 2, 2}, 0.5));

    EXPECT_NEAR(l.closedTrades[0].trade.swap, 2 * night(1000, 1.2, 1.5), 1e-12);        // 2 - 0.5
    EXPECT_NEAR(s.closedTrades[0].trade.swap, 2 * night(1000, 1.2, -2.5), 1e-12);       // -2 - 0.5
}

TEST(SwapBacktestTest, AMarkupWithoutRatesStillCharges)
{
    const AlignedData d = swapData({0, 1}, {1.2, 1.2});
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000)}, {closeOrder(1)}});
    SwapSchedule s;
    s.markupPct = 1.0;                                   // no differences at all

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, s);

    EXPECT_NEAR(r.closedTrades[0].trade.swap, night(1000, 1.2, -1.0), 1e-12);
}

TEST(SwapBacktestTest, AnUnknownDifferenceMeansNoInterest)
{
    const AlignedData d = swapData({0, 1, 2}, {1.2, 1.2, 1.2});
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000)}, {}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({std::nan(""), std::nan(""), std::nan("")}));

    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.swap, 0.0);
}

TEST(SwapBacktestTest, NoScheduleOrAnInactiveOneChangesNothing)
{
    const AlignedData d = swapData({0, 1, 2}, {1.2, 1.3, 1.1});
    ScriptedMulti a({{openOrder(Direction::Long, 1000)}, {}, {closeOrder(1)}});
    ScriptedMulti b({{openOrder(Direction::Long, 1000)}, {}, {closeOrder(1)}});

    const BacktestResult plain = runMultiBacktest(d, a, kCash);
    const BacktestResult inactive = runMultiBacktest(d, b, kCash, {}, SwapSchedule{});

    EXPECT_DOUBLE_EQ(plain.finalEquity, inactive.finalEquity);
    EXPECT_DOUBLE_EQ(plain.closedTrades[0].pnl, inactive.closedTrades[0].pnl);
    EXPECT_DOUBLE_EQ(plain.closedTrades[0].trade.swap, 0.0);
}

TEST(SwapBacktestTest, NothingIsChargedWhileFlat)
{
    const AlignedData d = swapData({0, 1, 2, 3}, {1.2, 1.2, 1.2, 1.2});
    ScriptedMulti strategy({{}, {openOrder(Direction::Long, 1000)}, {closeOrder(1)}, {}});     // held only from day 1 to day 2

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({2, 2, 2, 2}));

    EXPECT_NEAR(r.closedTrades[0].trade.swap, night(1000, 1.2, 2.0), 1e-12);                 // one night, not three
    EXPECT_NEAR(r.finalEquity, kCash + night(1000, 1.2, 2.0), 1e-9);
}

TEST(SwapBacktestTest, AStopHitDuringTheDayStillPaysTheNightBefore)
{
    AlignedData d;
    d.symbols = {"EURUSD"};
    d.snapshots.push_back(snap(0, {flatBar(0, 1.2)}));
    d.snapshots.push_back(snap(kSwapDay, {makeBar(kSwapDay, 1.2, 1.2, 1.0, 1.1)}));         // the low takes out the stop at 1.1
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000, 1.1)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, scheduleOf({2, 2}));

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_NEAR(r.closedTrades[0].trade.swap, night(1000, 1.2, 2.0), 1e-12);
}

TEST(SwapBacktestTest, ATradeOnAnAssetWithNoBarTodayStillAccruesAtItsLastClose)
{
    AlignedData d;
    d.symbols = {"EURUSD", "GBPUSD"};
    d.snapshots.push_back(snap(0, {flatBar(0, 1.2), flatBar(0, 1.3)}));
    d.snapshots.push_back(snap(kSwapDay, {std::nullopt, flatBar(kSwapDay, 1.3)}));          // EURUSD has no bar today
    d.snapshots.push_back(snap(2 * kSwapDay, {flatBar(2 * kSwapDay, 1.25), flatBar(2 * kSwapDay, 1.3)}));
    SwapSchedule s;
    s.differentialPct = {{2, 2, 2}, {0, 0, 0}};
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000, std::nullopt, std::nullopt, 0)}, {}, {closeOrder(1)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, s);

    // night 1 (no bar on day 1 does not stop it) is worth the day-0 close 1.2; night 2 the last known close, still 1.2
    EXPECT_NEAR(r.closedTrades[0].trade.swap, 2 * night(1000, 1.2, 2.0), 1e-12);
}

TEST(SwapBacktestTest, EachAssetUsesItsOwnRow)
{
    AlignedData d;
    d.symbols = {"EURUSD", "USDJPY"};
    for (int i = 0; i < 3; ++i)
    {
        const std::int64_t t = static_cast<std::int64_t>(i) * kSwapDay;
        d.snapshots.push_back(snap(t, {flatBar(t, 1.2), flatBar(t, 100.0)}));
    }
    SwapSchedule s;
    s.differentialPct = {{2, 2, 2}, {-3, -3, -3}};
    ScriptedMulti strategy({{openOrder(Direction::Long, 1000, std::nullopt, std::nullopt, 0),
                             openOrder(Direction::Long, 10, std::nullopt, std::nullopt, 1)}, {}, {closeOrder(1), closeOrder(2)}});

    const BacktestResult r = runMultiBacktest(d, strategy, kCash, {}, s);

    ASSERT_EQ(r.closedTrades.size(), 2u);
    EXPECT_NEAR(r.closedTrades[0].trade.swap, 2 * night(1000, 1.2, 2.0), 1e-12);
    EXPECT_NEAR(r.closedTrades[1].trade.swap, 2 * night(10, 100.0, -3.0), 1e-12);
}

TEST(MultiBacktesterTimestampTest, OnePerEquityPointFromTheSnapshots)
{
    ScriptedMulti s;
    const BacktestResult r = runMultiBacktest(
        makeData(1, {snap(10, {flatBar(10, 100)}), snap(20, {std::nullopt}), snap(35, {flatBar(35, 102)})}), s, kCash);

    EXPECT_EQ(r.timestamps, (std::vector<std::int64_t>{10, 20, 35}));
}

// ---------- closing part of a trade ----------
//
// An order from closePartOrder(id, quantity) closes only that quantity of the trade, at the close of its asset's bar and with
// the same spread as a full close; the rest stays open under the same id with its stops. A quantity of the whole trade or more
// closes all of it. If the asset has no bar today the order is ignored.

TEST(PartialCloseTest, ClosesPartAtTheCloseWithTheSpreadAndKeepsTheRest)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 110)})});
    ScriptedMulti s({{openOrder(Direction::Long, 10, std::nullopt, std::nullopt, 0)}, {closePartOrder(1, 4)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash, {2.0});

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.quantity, 4.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 109.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].pnl, 32.0);                    // 4 * (109 - 101)
    ASSERT_EQ(r.openTrades.size(), 1u);
    EXPECT_EQ(r.openTrades[0].id, 1);
    EXPECT_DOUBLE_EQ(r.openTrades[0].quantity, 6.0);
    EXPECT_DOUBLE_EQ(r.finalEquity, kCash + 32.0 + 6.0 * (110 - 101));
}

TEST(PartialCloseTest, TheRestKeepsItsStopAndIsStoppedOutLater)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 100)}),
                                       snap(3, {makeBar(3, 100, 100, 90, 95)})});
    ScriptedMulti s({{openOrder(Direction::Long, 10, 95.0, std::nullopt, 0)}, {closePartOrder(1, 4)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.closedTrades.size(), 2u);
    EXPECT_EQ(r.closedTrades[0].reason, ExitReason::Signal);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.quantity, 4.0);
    EXPECT_EQ(r.closedTrades[1].reason, ExitReason::StopLoss);
    EXPECT_DOUBLE_EQ(r.closedTrades[1].trade.quantity, 6.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[1].pnl, -30.0);                   // 6 * (95 - 100)
    EXPECT_TRUE(r.openTrades.empty());
}

TEST(PartialCloseTest, TheWholeQuantityOrMoreClosesTheTrade)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 110)})});
    ScriptedMulti s({{openOrder(Direction::Long, 10, std::nullopt, std::nullopt, 0)}, {closePartOrder(1, 99)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.quantity, 10.0);
    EXPECT_TRUE(r.openTrades.empty());
}

TEST(PartialCloseTest, IsIgnoredWhenTheAssetHasNoBarToday)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {std::nullopt})});
    ScriptedMulti s({{openOrder(Direction::Long, 10, std::nullopt, std::nullopt, 0)}, {closePartOrder(1, 4)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    EXPECT_TRUE(r.closedTrades.empty());
    ASSERT_EQ(r.openTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.openTrades[0].quantity, 10.0);
}

TEST(PartialCloseTest, AnUnknownIdIsIgnored)
{
    const AlignedData d = makeData(1, {snap(1, {flatBar(1, 100)}), snap(2, {flatBar(2, 110)})});
    ScriptedMulti s({{openOrder(Direction::Long, 10, std::nullopt, std::nullopt, 0)}, {closePartOrder(42, 4)}});

    const BacktestResult r = runMultiBacktest(d, s, kCash);

    EXPECT_TRUE(r.closedTrades.empty());
    EXPECT_DOUBLE_EQ(r.openTrades[0].quantity, 10.0);
}
