#include <algorithm>

#include "portfolio.hpp"

Portfolio::Portfolio(double startingCash) : cash_(startingCash) {}

int Portfolio::open(Direction d, double qty, double price, std::int64_t time,
        std::optional<double> sl, std::optional<double> tp, int asset)
{
    Trade t;
    t.id = nextId_++;
    t.asset = asset;
    t.direction = d;
    t.quantity = qty;
    t.entryPrice = price;
    t.entryTime = time;
    t.stopLoss = sl;
    t.takeProfit = tp;
    t.initialStop = sl;

    open_.push_back(t);
    return t.id;
}

bool Portfolio::close(int id, double price, std::int64_t time, ExitReason why)
{
    auto it = std::find_if(open_.begin(), open_.end(),
    [id](const Trade& t) {return t.id == id;});
    if (it == open_.end())
        return false;

    ClosedTrade c;
    c.trade = *it;
    c.exitPrice = price;
    c.exitTime = time;
    c.reason = why;
    c.pnl = pnlOf(*it, price) + it->swap;

    cash_ += c.pnl;
    closed_.push_back(c);
    open_.erase(it);

    return true;
}

bool Portfolio::closePart(int id, double quantity, double price, std::int64_t time, ExitReason why)
{
    auto it = std::find_if(open_.begin(), open_.end(),
    [id](const Trade& t) {return t.id == id;});
    if (it == open_.end() || !(quantity > 0.0))      // written this way so that NaN is refused too
        return false;

    if (quantity >= it->quantity)
        return close(id, price, time, why);

    // The closed part is a copy of the trade with its share of the quantity and of the swap; the open trade keeps the rest.
    const double share = quantity / it->quantity;
    ClosedTrade c;
    c.trade = *it;
    c.trade.quantity = quantity;
    c.trade.swap = it->swap * share;
    c.exitPrice = price;
    c.exitTime = time;
    c.reason = why;
    c.pnl = pnlOf(c.trade, price) + c.trade.swap;

    cash_ += c.pnl;
    closed_.push_back(c);

    it->quantity -= quantity;
    it->swap -= c.trade.swap;
    return true;
}

bool Portfolio::moveStop(int id, double price, ExitReason why)
{
    auto it = std::find_if(open_.begin(), open_.end(),
    [id](const Trade& t) {return t.id == id;});
    if (it == open_.end())
        return false;

    it->stopLoss = price;
    it->stopReason = why;
    return true;
}

bool Portfolio::accrueSwap(int id, double amount)
{
    auto it = std::find_if(open_.begin(), open_.end(),
    [id](const Trade& t) {return t.id == id;});
    if (it == open_.end())
        return false;

    it->swap += amount;
    return true;
}

double Portfolio::equity(double markPrice) const
{
    double total = cash_;
    for (const Trade t : open_)
        total += pnlOf(t, markPrice) + t.swap;
    return total;
}

double Portfolio::equity(const std::vector<double>& marks) const
{
    double total = cash_;
    for (const Trade& t : open_)
    {
        total += t.swap;
        // Only value the trade if we have a mark for its asset.
        if (t.asset >= 0 && static_cast<std::size_t>(t.asset) < marks.size())
            total += pnlOf(t, marks[t.asset]);
    }
    return total;
}
