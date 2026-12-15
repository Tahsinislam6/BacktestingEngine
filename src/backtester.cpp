#include "backtester.hpp"

#include "cost.hpp"

#include <algorithm>

namespace
{
    void checkStops(Portfolio& portfolio, const Trade& t, const Bar& bar, double costPct)
    {
        const bool isLong = t.direction == Direction::Long;
        const bool stopHit = t.stopLoss && (isLong ? bar.low <= *t.stopLoss : bar.high >= *t.stopLoss);
        const bool targetHit = t.takeProfit && (isLong ? bar.high >= *t.takeProfit : bar.low <= *t.takeProfit);

        if (stopHit) // sl has priority if both sl and tp hit
        {
            // get worse price between bar open or stop loss
            double price = isLong ? std::min(*t.stopLoss, bar.open) : std::max(*t.stopLoss, bar.open);
            portfolio.close(t.id, priceWithCost(price, !isLong, costPct), bar.timestamp, t.stopReason);
        }
        else if (targetHit)
        {
            // get better price between bar open or take profit
            double price = isLong ? std::max(*t.takeProfit, bar.open) : std::min(*t.takeProfit, bar.open);
            portfolio.close(t.id, priceWithCost(price, !isLong, costPct), bar.timestamp, ExitReason::TakeProfit);
        }
    }

    void fill(Portfolio& portfolio, const Order& order, const Bar& bar, double costPct)
    {
        if (order.type == OrderType::Open)
        {
            const bool buying = order.direction == Direction::Long;
            portfolio.open(order.direction, order.quantity, priceWithCost(bar.close, buying, costPct), bar.timestamp,
                           order.stopLoss, order.takeProfit);
        }
        else if (order.type == OrderType::MoveStop)
        {
            if (order.stopLoss)
                portfolio.moveStop(order.tradeId, *order.stopLoss, order.reason);
        }
        else
        {
            // A close order only has a trade id, so look the trade up to learn whether closing it buys or sells.
            const std::vector<Trade>& trades = portfolio.openTrades();
            auto it = std::find_if(trades.begin(), trades.end(),
                [&](const Trade& t) { return t.id == order.tradeId; });
            if (it == trades.end())
                return;   // unknown or already closed id: ignore

            const double price = priceWithCost(bar.close, it->direction == Direction::Short, costPct);
            if (order.quantity > 0.0)
                portfolio.closePart(order.tradeId, order.quantity, price, bar.timestamp, order.reason);
            else
                portfolio.close(order.tradeId, price, bar.timestamp, order.reason);
        }
    }
}

BacktestResult runBacktest(const BarSeries& series, Strategy& strategy, double startingCash, double costPct)
{
    Portfolio portfolio(startingCash);
    BacktestResult result;

    for(const Bar& bar : series.bars)
    {
        const std::vector<Trade> snapshot = portfolio.openTrades();
        for (const Trade& t : snapshot)
            checkStops(portfolio, t, bar, costPct);

        for (const Order& order : strategy.onBar(bar, portfolio))
            fill(portfolio, order, bar, costPct);

        result.equityCurve.push_back(portfolio.equity(bar.close));
        result.timestamps.push_back(bar.timestamp);
    }

    result.closedTrades = portfolio.closedTrades();
    result.openTrades = portfolio.openTrades();
    result.finalEquity = result.equityCurve.empty() ? startingCash : result.equityCurve.back();

    return result;
}