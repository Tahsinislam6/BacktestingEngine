#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <optional>
#include <vector>

#include "metrics.hpp"

// These tests build BacktestResult by hand (a few equity numbers, a few trades),
// so every expected value can be checked with a calculator.
//
// Per-bar return:  eq[i] / eq[i-1] - 1, where the bar before the first one is startingCash.

namespace
{
const double kInf = std::numeric_limits<double>::infinity();

BacktestResult curve(std::vector<double> equity)
{
    BacktestResult r;
    r.equityCurve = std::move(equity);
    r.finalEquity = r.equityCurve.empty() ? 0.0 : r.equityCurve.back();
    return r;
}

ClosedTrade trade(double pnl, std::int64_t entry = 0, std::int64_t exit = 0,
                  Direction d = Direction::Long)
{
    ClosedTrade t;
    t.trade.direction = d;
    t.trade.entryTime = entry;
    t.exitTime = exit;
    t.pnl = pnl;
    return t;
}

BacktestResult withTrades(std::vector<double> pnls)
{
    BacktestResult r;
    for (double p : pnls)
        r.closedTrades.push_back(trade(p));
    return r;
}
}

// ---------- total return ----------

TEST(MetricsTotalReturnTest, Gain)
{
    EXPECT_NEAR(computeMetrics(curve({105, 110}), 100).totalReturn, 0.10, 1e-12);
}

TEST(MetricsTotalReturnTest, Loss)
{
    EXPECT_NEAR(computeMetrics(curve({90, 80}), 100).totalReturn, -0.20, 1e-12);
}

TEST(MetricsTotalReturnTest, Flat)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({100, 100}), 100).totalReturn, 0.0);
}

TEST(MetricsTotalReturnTest, UsesTheLastPointNotThePeak)
{
    EXPECT_NEAR(computeMetrics(curve({150, 120}), 100).totalReturn, 0.20, 1e-12);
}

// ---------- max drawdown ----------

TEST(MetricsDrawdownTest, ZeroWhenEquityOnlyRises)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({101, 102, 103}), 100).maxDrawdown, 0.0);
}

TEST(MetricsDrawdownTest, SingleDip)
{
    // peak 120, trough 90: (120 - 90) / 120
    EXPECT_NEAR(computeMetrics(curve({110, 120, 90}), 100).maxDrawdown, 0.25, 1e-12);
}

TEST(MetricsDrawdownTest, TheLargerOfTwoDipsWins)
{
    // dip 1: (120 - 108) / 120 = 0.10    dip 2: (130 - 104) / 130 = 0.20
    EXPECT_NEAR(computeMetrics(curve({100, 120, 108, 130, 104}), 100).maxDrawdown, 0.20, 1e-12);
}

TEST(MetricsDrawdownTest, NeverRecoveringStillCounts)
{
    EXPECT_NEAR(computeMetrics(curve({100, 50, 60}), 100).maxDrawdown, 0.50, 1e-12);
}

TEST(MetricsDrawdownTest, FallFromStartingCashCountsEvenIfTheCurveNeverRose)
{
    // the first point is already below the 100 we started with
    EXPECT_NEAR(computeMetrics(curve({90, 95}), 100).maxDrawdown, 0.10, 1e-12);
}

TEST(MetricsDrawdownTest, EmptyCurveIsZero)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({}), 100).maxDrawdown, 0.0);
}

// ---------- average drawdown ----------
// A drawdown starts when equity falls below its peak and ends when it is back at that peak (or the data ends).
// avgDrawdown is the mean of the deepest point of each one.

TEST(MetricsAvgDrawdownTest, ZeroWhenEquityOnlyRises)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({101, 102, 103}), 100).avgDrawdown, 0.0);
}

TEST(MetricsAvgDrawdownTest, MeanOfTheDeepestPointOfEachDrawdown)
{
    // drawdown 1: (120 - 108) / 120 = 0.10    drawdown 2: (130 - 104) / 130 = 0.20
    EXPECT_NEAR(computeMetrics(curve({100, 120, 108, 130, 104}), 100).avgDrawdown, 0.15, 1e-12);
}

TEST(MetricsAvgDrawdownTest, ALongDrawdownCountsOnceAtItsDeepestPoint)
{
    // one drawdown from 100: 90, 80, 95, then recovered. Then one of 0.10 from 100.
    EXPECT_NEAR(computeMetrics(curve({90, 80, 95, 100, 90}), 100).avgDrawdown, 0.15, 1e-12);
}

TEST(MetricsAvgDrawdownTest, ReturningExactlyToThePeakEndsTheDrawdown)
{
    // 0.10, back to 100, 0.30
    EXPECT_NEAR(computeMetrics(curve({90, 100, 70}), 100).avgDrawdown, 0.20, 1e-12);
}

TEST(MetricsAvgDrawdownTest, EmptyCurveIsZero)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({}), 100).avgDrawdown, 0.0);
}

// ---------- max drawdown days ----------
// The longest time from a peak until equity is back at it (or until the last bar), in calendar days.

namespace
{
// `days[i]` is the day number of equity point i.
BacktestResult dated(std::vector<double> equity, std::vector<std::int64_t> days)
{
    BacktestResult r = curve(std::move(equity));
    for (std::int64_t d : days)
        r.timestamps.push_back(d * kTimestampUnitsPerDay);
    return r;
}
}

TEST(MetricsDrawdownDaysTest, ZeroWhenEquityOnlyRises)
{
    EXPECT_DOUBLE_EQ(computeMetrics(dated({101, 102, 103}, {0, 1, 2}), 100).maxDrawdownDays, 0.0);
}

TEST(MetricsDrawdownDaysTest, RunsFromThePeakToTheRecovery)
{
    // peak on day 1, back above it on day 10
    EXPECT_DOUBLE_EQ(computeMetrics(dated({100, 120, 110, 115, 121}, {0, 1, 2, 3, 10}), 100).maxDrawdownDays, 9.0);
}

TEST(MetricsDrawdownDaysTest, TheLongestOneWinsNotTheDeepest)
{
    // deep: day 0 to 2. shallow: day 2 to 22.
    const BacktestResult r = dated({100, 50, 100, 99, 100}, {0, 1, 2, 12, 22});
    EXPECT_DOUBLE_EQ(computeMetrics(r, 100).maxDrawdownDays, 20.0);
}

TEST(MetricsDrawdownDaysTest, ALaterShorterOneDoesNotReplaceIt)
{
    EXPECT_DOUBLE_EQ(computeMetrics(dated({90, 100, 90, 100}, {0, 20, 21, 22}), 100).maxDrawdownDays, 20.0);
}

TEST(MetricsDrawdownDaysTest, NeverRecoveringCountsToTheLastBar)
{
    EXPECT_DOUBLE_EQ(computeMetrics(dated({100, 90, 95}, {0, 5, 30}), 100).maxDrawdownDays, 30.0);
}

TEST(MetricsDrawdownDaysTest, AFallOnTheFirstBarIsCountedFromTheFirstBar)
{
    EXPECT_DOUBLE_EQ(computeMetrics(dated({90, 95}, {3, 7}), 100).maxDrawdownDays, 4.0);
}

TEST(MetricsDrawdownDaysTest, TimeSpentFlatAtThePeakIsNotDrawdown)
{
    // flat until day 50, so the drawdown starts there and ends on day 52
    EXPECT_DOUBLE_EQ(computeMetrics(dated({100, 100, 90, 100}, {0, 50, 51, 52}), 100).maxDrawdownDays, 2.0);
}

TEST(MetricsDrawdownDaysTest, KeepsPartsOfADay)
{
    BacktestResult r = curve({100, 90, 100});
    r.timestamps = {0, kTimestampUnitsPerDay / 4, kTimestampUnitsPerDay / 2};
    EXPECT_DOUBLE_EQ(computeMetrics(r, 100).maxDrawdownDays, 0.5);
}

TEST(MetricsDrawdownDaysTest, ZeroWithoutOneTimestampPerEquityPoint)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({100, 90}), 100).maxDrawdownDays, 0.0);
    EXPECT_DOUBLE_EQ(computeMetrics(dated({100, 90, 80}, {0, 1}), 100).maxDrawdownDays, 0.0);
}

// ---------- R squared ----------
// How closely the equity curve follows a straight line (equity against bar number): 1 = a perfect line, 0 = no line at all.

TEST(MetricsRSquaredTest, AStraightRisingLineIsOne)
{
    EXPECT_NEAR(computeMetrics(curve({101, 102, 103, 104}), 100).rSquared, 1.0, 1e-12);
}

TEST(MetricsRSquaredTest, AStraightFallingLineIsAlsoOne)
{
    EXPECT_NEAR(computeMetrics(curve({99, 98, 97}), 100).rSquared, 1.0, 1e-12);
}

TEST(MetricsRSquaredTest, HandComputedExample)
{
    // x = 0,1,2  y = 1,3,2: Sxy = 1, Sxx = 2, Syy = 2 => 1 / 4
    EXPECT_NEAR(computeMetrics(curve({1, 3, 2}), 1).rSquared, 0.25, 1e-12);
}

TEST(MetricsRSquaredTest, StartingCashIsNotAPointOnTheLine)
{
    EXPECT_NEAR(computeMetrics(curve({201, 202, 203}), 100).rSquared, 1.0, 1e-12);
}

TEST(MetricsRSquaredTest, FlatOneBarAndEmptyCurvesAreZero)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({100, 100, 100}), 100).rSquared, 0.0);
    EXPECT_DOUBLE_EQ(computeMetrics(curve({110}), 100).rSquared, 0.0);
    EXPECT_DOUBLE_EQ(computeMetrics(curve({}), 100).rSquared, 0.0);
}

// ---------- CAGR ----------

TEST(MetricsCagrTest, OneYearOfBarsEqualsTotalReturn)
{
    std::vector<double> eq(251, 100.0);
    eq.push_back(110.0);                      // 252 bars = one year

    EXPECT_NEAR(computeMetrics(curve(eq), 100, 252).cagr, 0.10, 1e-12);
}

TEST(MetricsCagrTest, TwoYearsOfBarsTakesTheRoot)
{
    // 2 bars with 1 bar per year = 2 years; 1.21 total => 1.1 per year
    EXPECT_NEAR(computeMetrics(curve({110, 121}), 100, 1).cagr, 0.10, 1e-12);
}

TEST(MetricsCagrTest, HalfAYearCompoundsUp)
{
    // 1 bar with 2 bars per year = half a year; +10% in half a year => 1.1^2 - 1
    EXPECT_NEAR(computeMetrics(curve({110}), 100, 2).cagr, 0.21, 1e-12);
}

TEST(MetricsCagrTest, EmptyCurveIsZero)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({}), 100).cagr, 0.0);
}

// ---------- Sharpe ----------

TEST(MetricsSharpeTest, HandComputedExample)
{
    // returns +0.1, -0.1, +0.1: mean 0.1/3, sample stdev 0.2/sqrt(3) => sqrt(3)/6
    const double expected = std::sqrt(3.0) / 6.0;

    EXPECT_NEAR(computeMetrics(curve({110, 99, 108.9}), 100, 1).sharpe, expected, 1e-9);
}

TEST(MetricsSharpeTest, AnnualisingMultipliesBySqrtOfPeriods)
{
    const double one  = computeMetrics(curve({110, 99, 108.9}), 100, 1).sharpe;
    const double four = computeMetrics(curve({110, 99, 108.9}), 100, 4).sharpe;

    EXPECT_NEAR(four, 2.0 * one, 1e-9);
}

TEST(MetricsSharpeTest, DefaultPeriodsPerYearIs260)
{
    const BacktestResult r = curve({110, 99, 108.9});

    EXPECT_DOUBLE_EQ(computeMetrics(r, 100).sharpe, computeMetrics(r, 100, 260).sharpe);
}

TEST(MetricsSharpeTest, ConstantReturnsGiveZeroNotInfinity)
{
    // every bar doubles: returns are exactly 1, 1, 1 so the stdev is 0
    EXPECT_DOUBLE_EQ(computeMetrics(curve({200, 400, 800}), 100, 1).sharpe, 0.0);
}

TEST(MetricsSharpeTest, FlatCurveIsZero)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({100, 100, 100}), 100).sharpe, 0.0);
}

TEST(MetricsSharpeTest, OneBarIsZero)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({110}), 100).sharpe, 0.0);
}

TEST(MetricsSharpeTest, EmptyCurveIsZero)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({}), 100).sharpe, 0.0);
}

TEST(MetricsSharpeTest, NegativeWhenTheMeanReturnIsNegative)
{
    EXPECT_LT(computeMetrics(curve({90, 99, 80}), 100, 1).sharpe, 0.0);
}

// ---------- Sortino ----------

TEST(MetricsSortinoTest, HandComputedExample)
{
    // returns +0.1, -0.1, +0.1: mean 0.1/3; downside = sqrt(0.01/3) => 1/sqrt(3)
    const double expected = 1.0 / std::sqrt(3.0);

    EXPECT_NEAR(computeMetrics(curve({110, 99, 108.9}), 100, 1).sortino, expected, 1e-9);
}

TEST(MetricsSortinoTest, AnnualisingMultipliesBySqrtOfPeriods)
{
    const double one = computeMetrics(curve({110, 99, 108.9}), 100, 1).sortino;
    const double nine = computeMetrics(curve({110, 99, 108.9}), 100, 9).sortino;

    EXPECT_NEAR(nine, 3.0 * one, 1e-9);
}

TEST(MetricsSortinoTest, NoDownsideMovesGivesZeroNotInfinity)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({110, 121}), 100, 1).sortino, 0.0);
}

TEST(MetricsSortinoTest, EmptyCurveIsZero)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({}), 100).sortino, 0.0);
}

// ---------- MAR ----------

TEST(MetricsMarTest, CagrDividedByMaxDrawdown)
{
    // {90, 121}, 1 bar per year: 2 years, 1.21x => cagr 0.10; drawdown 10/100 = 0.10
    EXPECT_NEAR(computeMetrics(curve({90, 121}), 100, 1).mar, 1.0, 1e-9);
}

TEST(MetricsMarTest, ZeroWhenThereIsNoDrawdown)
{
    EXPECT_DOUBLE_EQ(computeMetrics(curve({110, 121}), 100, 1).mar, 0.0);
}

// ---------- trade metrics ----------

TEST(MetricsTradesTest, NoTradesMeansEveryTradeMetricIsZero)
{
    const Metrics m = computeMetrics(curve({100, 100}), 100);

    EXPECT_EQ(m.trades, 0);
    EXPECT_DOUBLE_EQ(m.winRate, 0.0);
    EXPECT_DOUBLE_EQ(m.profitFactor, 0.0);
    EXPECT_DOUBLE_EQ(m.expectancy, 0.0);
    EXPECT_DOUBLE_EQ(m.avgHoldingTime, 0.0);
}

TEST(MetricsTradesTest, CountsClosedTrades)
{
    EXPECT_EQ(computeMetrics(withTrades({1, -1, 2}), 100).trades, 3);
}

TEST(MetricsTradesTest, WinRateWithAMix)
{
    EXPECT_DOUBLE_EQ(computeMetrics(withTrades({100, -50, 50, -25}), 100).winRate, 0.5);
}

TEST(MetricsTradesTest, WinRateAllWinnersAndAllLosers)
{
    EXPECT_DOUBLE_EQ(computeMetrics(withTrades({10, 20}), 100).winRate, 1.0);
    EXPECT_DOUBLE_EQ(computeMetrics(withTrades({-10, -20}), 100).winRate, 0.0);
}

TEST(MetricsTradesTest, ABreakEvenTradeCountsAsATradeButNotAWin)
{
    const Metrics m = computeMetrics(withTrades({10, 0}), 100);

    EXPECT_EQ(m.trades, 2);
    EXPECT_DOUBLE_EQ(m.winRate, 0.5);
}

TEST(MetricsTradesTest, ProfitFactorIsGrossProfitOverGrossLoss)
{
    // profit 150, loss 75
    EXPECT_DOUBLE_EQ(computeMetrics(withTrades({100, -50, 50, -25}), 100).profitFactor, 2.0);
}

TEST(MetricsTradesTest, ProfitFactorIsInfinityWithProfitAndNoLosses)
{
    EXPECT_EQ(computeMetrics(withTrades({10, 20}), 100).profitFactor, kInf);
}

TEST(MetricsTradesTest, ProfitFactorIsZeroWithOnlyLosses)
{
    EXPECT_DOUBLE_EQ(computeMetrics(withTrades({-10, -20}), 100).profitFactor, 0.0);
}

TEST(MetricsTradesTest, ProfitFactorIsZeroWhenEveryTradeIsBreakEven)
{
    EXPECT_DOUBLE_EQ(computeMetrics(withTrades({0, 0}), 100).profitFactor, 0.0);
}

TEST(MetricsTradesTest, ExpectancyIsTheAveragePnl)
{
    // (100 - 50 + 50 - 25) / 4
    EXPECT_DOUBLE_EQ(computeMetrics(withTrades({100, -50, 50, -25}), 100).expectancy, 18.75);
}

// ---------- expectancy in R ----------
// R = pnl / initial risk, where the initial risk = |entry - initialStop| x quantity. A trade that lost exactly its stop is -1R.

namespace
{
ClosedTrade rTrade(double entry, std::optional<double> stop, double quantity, double pnl, Direction d = Direction::Long)
{
    ClosedTrade t;
    t.trade.direction = d;
    t.trade.entryPrice = entry;
    t.trade.initialStop = stop;
    t.trade.quantity = quantity;
    t.pnl = pnl;
    return t;
}

BacktestResult withClosed(std::vector<ClosedTrade> closed)
{
    BacktestResult r;
    r.closedTrades = std::move(closed);
    return r;
}
}

TEST(MetricsExpectancyRTest, ALongThatMadeTwiceItsRiskIsTwoR)
{
    // risk = |100 - 98| x 10 = 20; pnl 40
    const Metrics m = computeMetrics(withClosed({rTrade(100, 98, 10, 40)}), 10000);
    EXPECT_DOUBLE_EQ(m.expectancyR, 2.0);
    EXPECT_EQ(m.tradesWithRisk, 1);
}

TEST(MetricsExpectancyRTest, AShortThatHitItsStopIsMinusOneR)
{
    // risk = |100 - 103| x 5 = 15; pnl -15
    const Metrics m = computeMetrics(withClosed({rTrade(100, 103, 5, -15, Direction::Short)}), 10000);
    EXPECT_DOUBLE_EQ(m.expectancyR, -1.0);
}

TEST(MetricsExpectancyRTest, IsTheMeanOfEachTradesR)
{
    // +2R, -1R, +0.5R -> mean 0.5R (not the total pnl over the total risk)
    const Metrics m = computeMetrics(withClosed({rTrade(100, 98, 10, 40),
                                                 rTrade(50, 49, 100, -100),
                                                 rTrade(20, 19, 4, 2)}), 10000);
    EXPECT_DOUBLE_EQ(m.expectancyR, 0.5);
    EXPECT_EQ(m.tradesWithRisk, 3);
}

TEST(MetricsExpectancyRTest, DoesNotChangeWhenAllSizesScale)
{
    const Metrics a = computeMetrics(withClosed({rTrade(100, 98, 10, 40), rTrade(100, 98, 10, -20)}), 10000);
    const Metrics b = computeMetrics(withClosed({rTrade(100, 98, 1000, 4000), rTrade(100, 98, 1000, -2000)}), 10000);
    EXPECT_DOUBLE_EQ(a.expectancyR, b.expectancyR);
    EXPECT_NE(a.expectancy, b.expectancy);          // the money expectancy does change
}

TEST(MetricsExpectancyRTest, TradesWithoutAnInitialStopAreLeftOut)
{
    const Metrics m = computeMetrics(withClosed({rTrade(100, 98, 10, 40), rTrade(100, std::nullopt, 10, 1000)}), 10000);
    EXPECT_DOUBLE_EQ(m.expectancyR, 2.0);           // the 1000 trade has no R
    EXPECT_EQ(m.tradesWithRisk, 1);
    EXPECT_EQ(m.trades, 2);                         // but it still counts as a trade
}

TEST(MetricsExpectancyRTest, ATradeWhoseStopEqualsItsEntryHasNoRisk)
{
    const Metrics m = computeMetrics(withClosed({rTrade(100, 100, 10, 5), rTrade(100, 98, 10, -20)}), 10000);
    EXPECT_DOUBLE_EQ(m.expectancyR, -1.0);
    EXPECT_EQ(m.tradesWithRisk, 1);
}

TEST(MetricsExpectancyRTest, ZeroWhenNoTradeHasARisk)
{
    EXPECT_DOUBLE_EQ(computeMetrics(withClosed({}), 10000).expectancyR, 0.0);
    const Metrics m = computeMetrics(withClosed({rTrade(100, std::nullopt, 10, 40)}), 10000);
    EXPECT_DOUBLE_EQ(m.expectancyR, 0.0);
    EXPECT_EQ(m.tradesWithRisk, 0);
}

TEST(MetricsExpectancyRTest, UsesTheStoredPnlSoCostsAndSwapAreIn)
{
    // a price move worth +40 but costs of 5 leave a stored pnl of 35 -> 1.75R
    const Metrics m = computeMetrics(withClosed({rTrade(100, 98, 10, 35)}), 10000);
    EXPECT_DOUBLE_EQ(m.expectancyR, 1.75);
}

TEST(MetricsTradesTest, AverageHoldingTime)
{
    BacktestResult r;
    r.closedTrades.push_back(trade(1, 0, 100));     // held 100
    r.closedTrades.push_back(trade(1, 100, 400));   // held 300

    EXPECT_DOUBLE_EQ(computeMetrics(r, 100).avgHoldingTime, 200.0);
}

TEST(MetricsTradesTest, ShortTradesUseTheirStoredPnl)
{
    BacktestResult r;
    r.closedTrades.push_back(trade(40, 0, 10, Direction::Short));
    r.closedTrades.push_back(trade(-10, 0, 10, Direction::Short));

    const Metrics m = computeMetrics(r, 100);

    EXPECT_DOUBLE_EQ(m.winRate, 0.5);
    EXPECT_DOUBLE_EQ(m.profitFactor, 4.0);
    EXPECT_DOUBLE_EQ(m.expectancy, 15.0);
}

TEST(MetricsTradesTest, OpenTradesAreIgnoredByTradeMetrics)
{
    BacktestResult r = curve({100, 100});
    r.openTrades.push_back(Trade{});

    EXPECT_EQ(computeMetrics(r, 100).trades, 0);
}

TEST(MetricsTradesTest, TradeMetricsDoNotDependOnTheEquityCurve)
{
    BacktestResult r = withTrades({10, -5});     // no equity curve at all

    const Metrics m = computeMetrics(r, 100);

    EXPECT_EQ(m.trades, 2);
    EXPECT_DOUBLE_EQ(m.totalReturn, 0.0);
}
