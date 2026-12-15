#pragma once

#include "backtester.hpp"

struct Metrics
{
    // from the equity curve 
    double totalReturn{};      
    double cagr{};             
    double maxDrawdown{};      
    double avgDrawdown{};      // the mean of the deepest point of each drawdown (a fraction, like maxDrawdown). A drawdown starts
                               // when equity falls below its peak and ends when it is back at the peak, or at the last bar
    double maxDrawdownDays{};  // the longest drawdown in calendar days, from the peak to the recovery or the last bar;
                               // 0 if the result does not have one timestamp per equity value
    double rSquared{};         // R^2 of a straight line fitted to equity against bar number: 1 = perfectly straight, rising
                               // OR falling (check totalReturn for which); 0 for a flat curve or fewer than 2 bars
    double sharpe{};           
    double sortino{};          
    double mar{};             

    // from the closed trades (open trades are ignored) 
    int    trades{};
    double winRate{};          
    double profitFactor{};     
    double expectancy{};       // the average pnl per trade, in account money
    double expectancyR{};      // the average of pnl / initial risk, where risk = |entry - initialStop| x quantity (a trade that
                               // lost exactly its stop is -1R); trades with no initial stop or no risk are left out
    int    tradesWithRisk{};   // how many trades expectancyR is the average of
    double avgHoldingTime{};   // in the data's timestamp units (milliseconds); see kTimestampUnitsPerDay
};

Metrics computeMetrics(const BacktestResult& result, double startingCash, double periodsPerYear = 260.0);
