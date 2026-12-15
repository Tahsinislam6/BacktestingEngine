#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "trade.hpp"

class Portfolio
{
    public:
        explicit Portfolio(double startingCash);

        int open(Direction d, double qty, double price, std::int64_t time,
                std::optional<double> sl = std::nullopt,
                std::optional<double> tp = std::nullopt,
                int asset = 0);
        
        bool close(int id, double price, std::int64_t time, ExitReason why);

        // Closes `quantity` of an open trade at `price`. The part that closes is recorded as its own closed trade (same id,
        // the quantity closed); the rest stays open under the same id with the smaller quantity and the same entry and stops.
        // The trade's swap so far is shared out in proportion to quantity. A quantity of the whole trade or more closes the
        // whole trade, like close(). Returns false (and does nothing) for an unknown id or a quantity that is not above 0.
        bool closePart(int id, double quantity, double price, std::int64_t time, ExitReason why);

        // Gives an open trade a new stop; a hit of it is recorded as `why`. The trade's initialStop is not touched.
        // Returns false (and does nothing) if there is no open trade with that id.
        bool moveStop(int id, double price, ExitReason why);

        // Adds one night's financing (positive = earned) to an open trade. Returns false (and does nothing) if there is no open
        // trade with that id. A trade's swap is part of its result: the equity includes it, and so does its pnl on closing.
        bool accrueSwap(int id, double amount);

        double equity(double markPrice) const;

        // marks[asset] = price used to value open trades on that asset.
        // A trade whose asset has no mark is valued at its entry price (adds no PnL).
        double equity(const std::vector<double>& marks) const;

        // The engine stores the latest marks here every snapshot, so a strategy can just call equity().
        void setMarks(const std::vector<double>& marks) {marks_ = marks;}

        // Cash + open PnL at the marks stored by setMarks(). With no marks set, open trades add nothing.
        double equity() const {return equity(marks_);}

        const std::vector<Trade>& openTrades() const {return open_;}
        const std::vector<ClosedTrade>& closedTrades() const {return closed_;}

    private:
        double cash_{};
        int nextId_{1};
        std::vector<Trade> open_;
        std::vector<ClosedTrade> closed_;
        std::vector<double> marks_;
};