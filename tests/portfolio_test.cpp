#include <gtest/gtest.h>

#include <cmath>

#include "portfolio.hpp"

TEST(PortfolioTest, EquityWithNoTradesIsStartingCash)
{
    Portfolio p(10000.0);

    EXPECT_DOUBLE_EQ(p.equity(100.0), 10000.0);
    EXPECT_DOUBLE_EQ(p.equity(999.0), 10000.0);
}

TEST(PortfolioTest, OpenReturnsDifferentIds)
{
    Portfolio p(10000.0);

    int a = p.open(Direction::Long, 1, 100, 1);
    int b = p.open(Direction::Short, 1, 100, 2);

    EXPECT_NE(a, b);
}

TEST(PortfolioTest, FirstIdIsOne)
{
    Portfolio p(10000.0);

    EXPECT_EQ(p.open(Direction::Long, 1, 100, 1), 1);
    EXPECT_EQ(p.open(Direction::Long, 1, 100, 2), 2);
}

TEST(PortfolioTest, OpenDoesNotChangeEquityAtEntryPrice)
{
    Portfolio p(10000.0);
    p.open(Direction::Long, 2, 100, 1);

    EXPECT_DOUBLE_EQ(p.equity(100.0), 10000.0);
}

TEST(PortfolioTest, LongEquityRisesWhenPriceRises)
{
    Portfolio p(10000.0);
    p.open(Direction::Long, 2, 100, 1);

    EXPECT_DOUBLE_EQ(p.equity(110.0), 10020.0);
}

TEST(PortfolioTest, LongEquityFallsWhenPriceFalls)
{
    Portfolio p(10000.0);
    p.open(Direction::Long, 2, 100, 1);

    EXPECT_DOUBLE_EQ(p.equity(90.0), 9980.0);
}

TEST(PortfolioTest, ShortEquityRisesWhenPriceFalls)
{
    Portfolio p(10000.0);
    p.open(Direction::Short, 2, 100, 1);

    EXPECT_DOUBLE_EQ(p.equity(90.0), 10020.0);
}

TEST(PortfolioTest, ShortEquityFallsWhenPriceRises)
{
    Portfolio p(10000.0);
    p.open(Direction::Short, 2, 100, 1);

    EXPECT_DOUBLE_EQ(p.equity(110.0), 9980.0);
}

TEST(PortfolioTest, EquitySumsAllOpenTrades)
{
    Portfolio p(10000.0);
    p.open(Direction::Long, 1, 100, 1);    // +10 at 110
    p.open(Direction::Short, 3, 100, 2);   // -30 at 110

    EXPECT_DOUBLE_EQ(p.equity(110.0), 9980.0);
}

TEST(PortfolioTest, CloseReturnsTrueForKnownId)
{
    Portfolio p(10000.0);
    int id = p.open(Direction::Long, 1, 100, 1);

    EXPECT_TRUE(p.close(id, 110, 2, ExitReason::Signal));
}

TEST(PortfolioTest, CloseReturnsFalseForUnknownId)
{
    Portfolio p(10000.0);
    p.open(Direction::Long, 1, 100, 1);

    EXPECT_FALSE(p.close(999, 110, 2, ExitReason::Signal));
}

TEST(PortfolioTest, FailedCloseChangesNothing)
{
    Portfolio p(10000.0);
    p.open(Direction::Long, 2, 100, 1);

    p.close(999, 110, 2, ExitReason::Signal);

    EXPECT_DOUBLE_EQ(p.equity(110.0), 10020.0);
}

TEST(PortfolioTest, CloseLongBanksProfit)
{
    Portfolio p(10000.0);
    int id = p.open(Direction::Long, 2, 100, 1);

    p.close(id, 110, 2, ExitReason::Signal);

    // No open trades left, so equity is the same at any price.
    EXPECT_DOUBLE_EQ(p.equity(50.0), 10020.0);
    EXPECT_DOUBLE_EQ(p.equity(500.0), 10020.0);
}

TEST(PortfolioTest, CloseShortBanksProfit)
{
    Portfolio p(10000.0);
    int id = p.open(Direction::Short, 2, 100, 1);

    p.close(id, 90, 2, ExitReason::Signal);

    EXPECT_DOUBLE_EQ(p.equity(123.0), 10020.0);
}

TEST(PortfolioTest, CloseLosingTradeBanksLoss)
{
    Portfolio p(10000.0);
    int id = p.open(Direction::Long, 2, 100, 1);

    p.close(id, 90, 2, ExitReason::StopLoss);

    EXPECT_DOUBLE_EQ(p.equity(123.0), 9980.0);
}

TEST(PortfolioTest, ClosingTwiceFailsTheSecondTime)
{
    Portfolio p(10000.0);
    int id = p.open(Direction::Long, 1, 100, 1);

    EXPECT_TRUE(p.close(id, 110, 2, ExitReason::Signal));
    EXPECT_FALSE(p.close(id, 120, 3, ExitReason::Signal));
    EXPECT_DOUBLE_EQ(p.equity(0.0), 10010.0);   // second close did nothing
}

TEST(PortfolioTest, ClosingOneTradeLeavesTheOthersOpen)
{
    Portfolio p(10000.0);
    int a = p.open(Direction::Long, 1, 100, 1);
    p.open(Direction::Long, 1, 100, 2);

    p.close(a, 110, 3, ExitReason::Signal);   // banks +10

    // Trade b is still open: at 120 it adds +20 on top of the banked +10.
    EXPECT_DOUBLE_EQ(p.equity(120.0), 10030.0);
}

TEST(PortfolioTest, IdsAreNotReusedAfterClose)
{
    Portfolio p(10000.0);
    int a = p.open(Direction::Long, 1, 100, 1);
    p.close(a, 100, 2, ExitReason::Signal);

    int b = p.open(Direction::Long, 1, 100, 3);

    EXPECT_NE(a, b);
}

TEST(PortfolioTest, OpenAcceptsStopLossAndTakeProfit)
{
    Portfolio p(10000.0);

    int id = p.open(Direction::Long, 1, 100, 1, 95.0, 110.0);

    EXPECT_TRUE(p.close(id, 100, 2, ExitReason::Signal));
}

TEST(PortfolioTest, OpenTradesListsOpenedTrades)
{
    Portfolio p(10000.0);
    int id = p.open(Direction::Short, 2, 100, 5, 105.0, 90.0);

    ASSERT_EQ(p.openTrades().size(), 1u);
    const Trade& t = p.openTrades()[0];
    EXPECT_EQ(t.id, id);
    EXPECT_EQ(t.direction, Direction::Short);
    EXPECT_DOUBLE_EQ(t.quantity, 2.0);
    EXPECT_DOUBLE_EQ(t.entryPrice, 100.0);
    EXPECT_EQ(t.entryTime, 5);
    EXPECT_DOUBLE_EQ(*t.stopLoss, 105.0);
    EXPECT_DOUBLE_EQ(*t.takeProfit, 90.0);
}

TEST(PortfolioTest, CloseMovesTradeToClosedList)
{
    Portfolio p(10000.0);
    int id = p.open(Direction::Long, 2, 100, 1);

    p.close(id, 110, 9, ExitReason::TakeProfit);

    EXPECT_TRUE(p.openTrades().empty());
    ASSERT_EQ(p.closedTrades().size(), 1u);
    const ClosedTrade& c = p.closedTrades()[0];
    EXPECT_EQ(c.trade.id, id);
    EXPECT_DOUBLE_EQ(c.exitPrice, 110.0);
    EXPECT_EQ(c.exitTime, 9);
    EXPECT_EQ(c.reason, ExitReason::TakeProfit);
    EXPECT_DOUBLE_EQ(c.pnl, 20.0);
}

// ---------- asset ----------

TEST(PortfolioTest, OpenWithoutAssetStoresZero)
{
    Portfolio p(10000.0);

    p.open(Direction::Long, 1, 100, 1);

    ASSERT_EQ(p.openTrades().size(), 1u);
    EXPECT_EQ(p.openTrades()[0].asset, 0);
}

TEST(PortfolioTest, OpenStoresTheAsset)
{
    Portfolio p(10000.0);

    p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 2);

    ASSERT_EQ(p.openTrades().size(), 1u);
    EXPECT_EQ(p.openTrades()[0].asset, 2);
}

TEST(PortfolioTest, OldStyleCallWithStopAndTargetStillWorks)
{
    Portfolio p(10000.0);

    p.open(Direction::Long, 1, 100, 1, 95.0, 110.0);

    const Trade& t = p.openTrades()[0];
    EXPECT_EQ(t.asset, 0);
    ASSERT_TRUE(t.stopLoss.has_value());
    EXPECT_DOUBLE_EQ(*t.stopLoss, 95.0);
    ASSERT_TRUE(t.takeProfit.has_value());
    EXPECT_DOUBLE_EQ(*t.takeProfit, 110.0);
}

TEST(PortfolioTest, TradesOnDifferentAssetsGetDifferentIdsAndKeepTheirAsset)
{
    Portfolio p(10000.0);

    int a = p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 0);
    int b = p.open(Direction::Short, 1, 50, 1, std::nullopt, std::nullopt, 5);

    EXPECT_NE(a, b);
    ASSERT_EQ(p.openTrades().size(), 2u);
    EXPECT_EQ(p.openTrades()[0].asset, 0);
    EXPECT_EQ(p.openTrades()[1].asset, 5);
}

TEST(PortfolioTest, AssetSurvivesIntoTheClosedTrade)
{
    Portfolio p(10000.0);
    int id = p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 3);

    p.close(id, 110, 2, ExitReason::Signal);

    ASSERT_EQ(p.closedTrades().size(), 1u);
    EXPECT_EQ(p.closedTrades()[0].trade.asset, 3);
}

TEST(PortfolioTest, ClosingOneAssetLeavesTheOtherOpen)
{
    Portfolio p(10000.0);
    int a = p.open(Direction::Long, 1, 100, 1, std::nullopt, std::nullopt, 0);
    p.open(Direction::Long, 1, 50, 1, std::nullopt, std::nullopt, 1);

    p.close(a, 105, 2, ExitReason::Signal);

    ASSERT_EQ(p.openTrades().size(), 1u);
    EXPECT_EQ(p.openTrades()[0].asset, 1);
}

// ---------- moving a stop ----------

TEST(PortfolioStopTest, OpenRecordsTheInitialStop)
{
    Portfolio p(10000.0);
    p.open(Direction::Long, 1, 100, 1, 95.0, std::nullopt);
    p.open(Direction::Long, 1, 100, 1);

    ASSERT_TRUE(p.openTrades()[0].initialStop.has_value());
    EXPECT_DOUBLE_EQ(*p.openTrades()[0].initialStop, 95.0);
    EXPECT_EQ(p.openTrades()[0].stopReason, ExitReason::StopLoss);
    EXPECT_FALSE(p.openTrades()[1].initialStop.has_value());
}

TEST(PortfolioStopTest, MoveStopChangesTheStopAndItsReasonButNotTheInitialStop)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 1, 100, 1, 95.0, 110.0);

    EXPECT_TRUE(p.moveStop(id, 100.0, ExitReason::Breakeven));

    const Trade& t = p.openTrades()[0];
    ASSERT_TRUE(t.stopLoss.has_value());
    EXPECT_DOUBLE_EQ(*t.stopLoss, 100.0);
    EXPECT_EQ(t.stopReason, ExitReason::Breakeven);
    EXPECT_DOUBLE_EQ(*t.initialStop, 95.0);
    EXPECT_DOUBLE_EQ(*t.takeProfit, 110.0);
}

TEST(PortfolioStopTest, MoveStopCanGiveAStopToATradeThatHadNone)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Short, 1, 100, 1);

    EXPECT_TRUE(p.moveStop(id, 101.0, ExitReason::Trailing));

    EXPECT_DOUBLE_EQ(*p.openTrades()[0].stopLoss, 101.0);
    EXPECT_FALSE(p.openTrades()[0].initialStop.has_value());
}

TEST(PortfolioStopTest, MoveStopReturnsFalseForAnUnknownOrClosedId)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 1, 100, 1, 95.0);
    p.close(id, 101, 2, ExitReason::Signal);

    EXPECT_FALSE(p.moveStop(id, 100.0, ExitReason::Breakeven));
    EXPECT_FALSE(p.moveStop(99, 100.0, ExitReason::Breakeven));
}

TEST(PortfolioStopTest, MoveStopLeavesEquityAlone)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 2, 100, 1, 95.0);
    const double before = p.equity(104.0);

    p.moveStop(id, 103.0, ExitReason::Trailing);

    EXPECT_DOUBLE_EQ(p.equity(104.0), before);
}

TEST(PortfolioStopTest, AClosedTradeKeepsTheMovedStopAndTheInitialOne)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 1, 100, 1, 95.0);
    p.moveStop(id, 100.0, ExitReason::Breakeven);
    p.close(id, 100.0, 2, ExitReason::Breakeven);

    const Trade& t = p.closedTrades()[0].trade;
    EXPECT_DOUBLE_EQ(*t.stopLoss, 100.0);
    EXPECT_DOUBLE_EQ(*t.initialStop, 95.0);
}

// ---------- swap accrued on an open trade ----------
// accrueSwap(id, amount) adds a night's financing (positive = earned) to an open trade. It is part of the trade's result:
// the equity includes it, and when the trade closes its pnl does.

TEST(PortfolioSwapTest, AccruedSwapIsPartOfTheEquity)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 10, 100, 1);

    EXPECT_TRUE(p.accrueSwap(id, 2.5));
    EXPECT_TRUE(p.accrueSwap(id, -0.5));

    EXPECT_DOUBLE_EQ(p.equity(100.0), 10002.0);                      // plain price, no price move
    EXPECT_DOUBLE_EQ(p.equity(std::vector<double>{100.0}), 10002.0);
    EXPECT_DOUBLE_EQ(p.equity(std::vector<double>{110.0}), 10102.0);        // 10 * 10 + 2
    EXPECT_DOUBLE_EQ(p.openTrades()[0].swap, 2.0);
}

TEST(PortfolioSwapTest, TheSwapOfATradeWithoutAMarkIsStillCounted)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Short, 10, 100, 1, std::nullopt, std::nullopt, 3);
    p.accrueSwap(id, 4.0);
    EXPECT_DOUBLE_EQ(p.equity(std::vector<double>{100.0}), 10004.0);        // asset 3 has no mark: valued at entry, plus swap
}

TEST(PortfolioSwapTest, ClosingPutsTheSwapIntoThePnlAndTheCash)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 10, 100, 1);
    p.accrueSwap(id, 3.0);

    p.close(id, 105.0, 2, ExitReason::Signal);

    ASSERT_EQ(p.closedTrades().size(), 1u);
    EXPECT_DOUBLE_EQ(p.closedTrades()[0].pnl, 53.0);                 // 10 * 5 + 3
    EXPECT_DOUBLE_EQ(p.closedTrades()[0].trade.swap, 3.0);
    EXPECT_DOUBLE_EQ(p.equity(105.0), 10053.0);
}

TEST(PortfolioSwapTest, AnUnknownIdIsRefusedAndChangesNothing)
{
    Portfolio p(10000.0);
    p.open(Direction::Long, 10, 100, 1);
    EXPECT_FALSE(p.accrueSwap(99, 5.0));
    EXPECT_DOUBLE_EQ(p.equity(100.0), 10000.0);
}

TEST(PortfolioSwapTest, ATradeStartsWithNoSwap)
{
    Portfolio p(10000.0);
    p.open(Direction::Long, 10, 100, 1);
    EXPECT_DOUBLE_EQ(p.openTrades()[0].swap, 0.0);
}

// ---------- closing part of a trade ----------
//
//   bool Portfolio::closePart(int id, double quantity, double price, std::int64_t time, ExitReason why);
//
// Closes `quantity` of an open trade at `price`. The part that closes is recorded as its own closed trade (same id, the
// quantity that was closed, the entry, stops and reason as given); what is left stays open under the same id with the
// smaller quantity and everything else unchanged. The trade's swap so far is shared out in proportion to quantity. The pnl of
// the part goes to cash, so the equity does not move at the moment of the split.
// A quantity of the whole trade or more closes the whole trade (exactly as close()). A quantity that is not above 0 (or not
// a number), and an unknown id, return false and change nothing.

TEST(PortfolioPartialCloseTest, ClosesPartAndKeepsTheRestOpenUnderTheSameId)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 10, 100, 1, 90.0, 120.0);

    EXPECT_TRUE(p.closePart(id, 4, 110, 2, ExitReason::Trailing));

    ASSERT_EQ(p.openTrades().size(), 1u);
    const Trade& left = p.openTrades()[0];
    EXPECT_EQ(left.id, id);
    EXPECT_DOUBLE_EQ(left.quantity, 6.0);
    EXPECT_DOUBLE_EQ(left.entryPrice, 100.0);
    EXPECT_EQ(left.entryTime, 1);
    ASSERT_TRUE(left.stopLoss.has_value());
    EXPECT_DOUBLE_EQ(*left.stopLoss, 90.0);
    ASSERT_TRUE(left.takeProfit.has_value());
    EXPECT_DOUBLE_EQ(*left.takeProfit, 120.0);
    ASSERT_TRUE(left.initialStop.has_value());
    EXPECT_DOUBLE_EQ(*left.initialStop, 90.0);

    ASSERT_EQ(p.closedTrades().size(), 1u);
    const ClosedTrade& part = p.closedTrades()[0];
    EXPECT_EQ(part.trade.id, id);
    EXPECT_DOUBLE_EQ(part.trade.quantity, 4.0);
    EXPECT_DOUBLE_EQ(part.trade.entryPrice, 100.0);
    EXPECT_DOUBLE_EQ(part.exitPrice, 110.0);
    EXPECT_EQ(part.exitTime, 2);
    EXPECT_EQ(part.reason, ExitReason::Trailing);
    EXPECT_DOUBLE_EQ(part.pnl, 40.0);
}

TEST(PortfolioPartialCloseTest, TheEquityDoesNotMoveAtTheSplit)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 10, 100, 1);
    const double before = p.equity(110.0);

    p.closePart(id, 4, 110, 2, ExitReason::Signal);

    EXPECT_DOUBLE_EQ(before, 10100.0);
    EXPECT_DOUBLE_EQ(p.equity(110.0), 10100.0);      // 10040 cash + 6 * 10 open
    EXPECT_DOUBLE_EQ(p.equity(120.0), 10160.0);      // only the 6 left still move with the price
}

TEST(PortfolioPartialCloseTest, AShortWorksTheOtherWayRound)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Short, 10, 100, 1);

    p.closePart(id, 4, 90, 2, ExitReason::Signal);

    ASSERT_EQ(p.closedTrades().size(), 1u);
    EXPECT_DOUBLE_EQ(p.closedTrades()[0].pnl, 40.0);
    EXPECT_DOUBLE_EQ(p.openTrades()[0].quantity, 6.0);
    EXPECT_EQ(p.openTrades()[0].direction, Direction::Short);
}

TEST(PortfolioPartialCloseTest, TheSwapIsSharedOutByQuantity)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 10, 100, 1);
    p.accrueSwap(id, 3.0);

    p.closePart(id, 4, 105, 2, ExitReason::Signal);

    EXPECT_DOUBLE_EQ(p.closedTrades()[0].trade.swap, 1.2);
    EXPECT_DOUBLE_EQ(p.closedTrades()[0].pnl, 21.2);                 // 4 * 5 + 1.2
    EXPECT_DOUBLE_EQ(p.openTrades()[0].swap, 1.8);
    EXPECT_DOUBLE_EQ(p.equity(105.0), 10053.0);                      // nothing lost or counted twice
}

TEST(PortfolioPartialCloseTest, TheWholeQuantityClosesTheWholeTrade)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 10, 100, 1);

    EXPECT_TRUE(p.closePart(id, 10, 110, 2, ExitReason::Signal));

    EXPECT_TRUE(p.openTrades().empty());
    ASSERT_EQ(p.closedTrades().size(), 1u);
    EXPECT_DOUBLE_EQ(p.closedTrades()[0].trade.quantity, 10.0);
    EXPECT_DOUBLE_EQ(p.closedTrades()[0].pnl, 100.0);
}

TEST(PortfolioPartialCloseTest, MoreThanTheTradeClosesOnlyTheTrade)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 10, 100, 1);

    EXPECT_TRUE(p.closePart(id, 25, 110, 2, ExitReason::Signal));

    EXPECT_TRUE(p.openTrades().empty());
    ASSERT_EQ(p.closedTrades().size(), 1u);
    EXPECT_DOUBLE_EQ(p.closedTrades()[0].trade.quantity, 10.0);      // what the trade had, not what was asked
    EXPECT_DOUBLE_EQ(p.closedTrades()[0].pnl, 100.0);
}

TEST(PortfolioPartialCloseTest, ARefusedCloseChangesNothing)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 10, 100, 1);

    EXPECT_FALSE(p.closePart(id, 0, 110, 2, ExitReason::Signal));
    EXPECT_FALSE(p.closePart(id, -3, 110, 2, ExitReason::Signal));
    EXPECT_FALSE(p.closePart(id, std::nan(""), 110, 2, ExitReason::Signal));
    EXPECT_FALSE(p.closePart(id + 1, 4, 110, 2, ExitReason::Signal));      // unknown id

    ASSERT_EQ(p.openTrades().size(), 1u);
    EXPECT_DOUBLE_EQ(p.openTrades()[0].quantity, 10.0);
    EXPECT_TRUE(p.closedTrades().empty());
    EXPECT_DOUBLE_EQ(p.equity(110.0), 10100.0);
}

TEST(PortfolioPartialCloseTest, CanBeRepeatedUntilNothingIsLeft)
{
    Portfolio p(10000.0);
    const int id = p.open(Direction::Long, 10, 100, 1);

    p.closePart(id, 4, 110, 2, ExitReason::Signal);
    p.closePart(id, 4, 120, 3, ExitReason::Signal);
    EXPECT_TRUE(p.closePart(id, 4, 130, 4, ExitReason::Signal));       // only 2 left: closes them

    EXPECT_TRUE(p.openTrades().empty());
    ASSERT_EQ(p.closedTrades().size(), 3u);
    EXPECT_DOUBLE_EQ(p.closedTrades()[2].trade.quantity, 2.0);
    EXPECT_DOUBLE_EQ(p.closedTrades()[0].pnl + p.closedTrades()[1].pnl + p.closedTrades()[2].pnl, 40.0 + 80.0 + 60.0);
}
