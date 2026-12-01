#include "metrics.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace
{
    // R^2 of the least-squares line through the points (0, y[0]), (1, y[1]), ...
    double rSquaredOf(const std::vector<double>& y)
    {
        if (y.size() < 2)
            return 0.0;

        const double n = static_cast<double>(y.size());
        const double meanX = (n - 1.0) / 2.0;
        double meanY{};
        for (double v : y)
            meanY += v;
        meanY /= n;

        double sxy{};
        double sxx{};
        double syy{};
        for (std::size_t i = 0; i < y.size(); ++i)
        {
            const double dx = static_cast<double>(i) - meanX;
            const double dy = y[i] - meanY;
            sxy += dx * dy;
            sxx += dx * dx;
            syy += dy * dy;
        }

        // A flat curve has nothing to explain (and would divide by zero).
        if (syy <= 1e-12)
            return 0.0;
        return sxy * sxy / (sxx * syy);
    }
}

Metrics computeMetrics(const BacktestResult& result, double startingCash, double periodsPerYear)
{
    Metrics m;
    const std::vector<double>& eq = result.equityCurve;
    if (!eq.empty())
    {
        const double n = static_cast<double>(eq.size());

        m.totalReturn = eq.back() / startingCash - 1.0;
        m.cagr = std::pow(eq.back() / startingCash, periodsPerYear / n) - 1.0;

        const std::vector<std::int64_t>& times = result.timestamps;
        const bool dated = times.size() == eq.size();

        std::vector<double> returns;
        double peak = startingCash;
        double previous = startingCash;

        // The drawdown we are currently in, if any.
        bool inDrawdown = false;
        double depth{};             // its deepest point so far
        std::size_t peakIndex{};    // the last bar that was at the peak (the first bar if none was yet)
        double sumDepths{};
        int drawdowns{};

        for (std::size_t i = 0; i < eq.size(); ++i)
        {
            const double e = eq[i];
            peak = std::max(peak, e);
            const double drop = (peak - e) / peak;
            m.maxDrawdown = std::max(m.maxDrawdown, drop);

            // Checked on the recovery bar too, so the time up to the recovery is counted.
            if (dated && (inDrawdown || drop > 0.0))
            {
                const double days = static_cast<double>(times[i] - times[peakIndex]) / kTimestampUnitsPerDay;
                m.maxDrawdownDays = std::max(m.maxDrawdownDays, days);
            }

            if (drop > 0.0)
            {
                inDrawdown = true;
                depth = std::max(depth, drop);
            }
            else
            {
                if (inDrawdown)     // just recovered: file this drawdown away
                {
                    sumDepths += depth;
                    ++drawdowns;
                    inDrawdown = false;
                    depth = 0.0;
                }
                peakIndex = i;
            }

            returns.push_back(e / previous - 1.0);
            previous = e;
        }

        if (inDrawdown)             // the data ended before it recovered
        {
            sumDepths += depth;
            ++drawdowns;
        }
        if (drawdowns > 0)
            m.avgDrawdown = sumDepths / drawdowns;

        m.rSquared = rSquaredOf(eq);

        double mean{};
        for (double r : returns)
            mean += r;
        mean /= n;

        if (returns.size() >= 2)
        {
            double sumSq{};
            for (double r : returns)
                sumSq += (r - mean) * (r - mean);
            const double stdev = std::sqrt(sumSq / (n - 1.0));
            if (stdev > 1e-12)
                m.sharpe = mean / stdev * std::sqrt(periodsPerYear);
        }

        double downSq{};
        for (double r: returns)
        {
            if (r < 0.0)
                downSq += r * r;
        }
        const double donwside = std::sqrt(downSq / n);
        if (donwside > 1e-12)
            m.sortino = mean / donwside * std::sqrt(periodsPerYear);

        if (m.maxDrawdown > 0.0)
            m.mar = m.cagr / m.maxDrawdown;
            


        
    }

    const std::vector<ClosedTrade>& closed = result.closedTrades;
    m.trades = static_cast<int>(closed.size());

    if (!closed.empty())
    {
        double grossProfit{};
        double grossLoss{};
        double totalPnL{};
        double totalHeld{};
        double totalR{};
        int wins = 0;

        for (const ClosedTrade& t : closed)
        {
            totalPnL += t.pnl;
            totalHeld += static_cast<double>(t.exitTime - t.trade.entryTime);

            if (t.trade.initialStop)
            {
                const double risk = std::abs(t.trade.entryPrice - *t.trade.initialStop) * t.trade.quantity;
                if (risk > 0.0)
                {
                    totalR += t.pnl / risk;
                    ++m.tradesWithRisk;
                }
            }

            if (t.pnl > 0.0) 
            {
                ++wins;
                grossProfit += t.pnl;
            }
            else if (t.pnl < 0.0)
            {
                grossLoss -= t.pnl;
            }
        }

        const double count = static_cast<double>(closed.size());
        m.winRate = wins / count;
        m.expectancy = totalPnL / count;
        m.avgHoldingTime = totalHeld / count;
        if (m.tradesWithRisk > 0)
            m.expectancyR = totalR / m.tradesWithRisk;

        if (grossLoss > 0.0)
            m.profitFactor = grossProfit / grossLoss;
        else if (grossProfit > 0.0)
            m.profitFactor = std::numeric_limits<double>::infinity();
    }

    return m;
}