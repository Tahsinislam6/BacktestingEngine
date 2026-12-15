#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "backtester.hpp"
#include "job.hpp"
#include "job_json.hpp"
#include "multi_backtester.hpp"
#include "parameter_grid.hpp"
#include "portfolio_job.hpp"
#include "portfolio_job_json.hpp"
#include "single_asset.hpp"
#include "sleeve.hpp"
#include "sweep_job.hpp"
#include "sweep_job_json.hpp"
#include "test_strategies.hpp"

namespace fs = std::filesystem;
using nlohmann::json;

// The trading cost: ONE number, costPct, in percent of the price, that stands for commission, slippage and spread together.
// Every fill is that much worse than the price it would otherwise get:
//   - buying (opening a long, closing a short) pays price * (1 + costPct / 100);
//   - selling (opening a short, closing a long) receives price * (1 - costPct / 100).
// It applies to orders, stops, targets and partial closes. A trade that is still open at the end has only paid to get in.
// 0, the default, changes nothing. A run, a sweep and a portfolio each take one costPct, from 0 up to (not including) 100.

namespace
{
Bar bar(std::int64_t t, double o, double h, double l, double c)
{
    Bar b;
    b.timestamp = t;
    b.open = o;
    b.high = h;
    b.low = l;
    b.close = c;
    return b;
}

Bar flat(std::int64_t t, double price) { return bar(t, price, price, price, price); }

BarSeries series(std::vector<Bar> bars)
{
    BarSeries s;
    s.symbol = "A";
    s.bars = std::move(bars);
    return s;
}

class Script : public Strategy
{
public:
    explicit Script(std::vector<std::vector<Order>> script) : script_(std::move(script)) {}
    std::vector<Order> onBar(const Bar&, const Portfolio&) override
    {
        const std::size_t i = calls_++;
        return i < script_.size() ? script_[i] : std::vector<Order>{};
    }

private:
    std::vector<std::vector<Order>> script_;
    std::size_t calls_{0};
};

constexpr double kCash = 10000.0;

BacktestResult runScript(std::vector<Bar> bars, std::vector<std::vector<Order>> script, double costPct)
{
    Script s(std::move(script));
    return runBacktest(series(std::move(bars)), s, kCash, costPct);
}

BacktestResult runMultiScript(std::vector<Bar> bars, std::vector<std::vector<Order>> script, double costPct,
                              std::vector<double> spreads = {})
{
    SingleAssetAdapter s(std::make_unique<Script>(std::move(script)));
    return runMultiBacktest(align({series(std::move(bars))}), s, kCash, spreads, {}, costPct);
}
}

// ---------- the one-asset backtester ----------

TEST(Cost, ALongPaysMoreToGetInAndReceivesLessToGetOut)
{
    const BacktestResult r = runScript({flat(1, 100), flat(2, 110)},
                                       {{openOrder(Direction::Long, 10)}, {closeOrder(1)}}, 1.0);
    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.entryPrice, 101.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 108.9);
    EXPECT_NEAR(r.closedTrades[0].pnl, 79.0, 1e-9);                 // 100 before costs
    EXPECT_NEAR(r.finalEquity, kCash + 79.0, 1e-9);
}

TEST(Cost, AShortSellsLowerAndBuysBackHigher)
{
    const BacktestResult r = runScript({flat(1, 100), flat(2, 110)},
                                       {{openOrder(Direction::Short, 10)}, {closeOrder(1)}}, 1.0);
    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.entryPrice, 99.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 111.1);
    EXPECT_NEAR(r.closedTrades[0].pnl, -121.0, 1e-9);
}

TEST(Cost, AnOpenTradeHasOnlyPaidToGetIn)
{
    const BacktestResult r = runScript({flat(1, 100)}, {{openOrder(Direction::Long, 10)}}, 1.0);
    EXPECT_NEAR(r.finalEquity, kCash - 10.0, 1e-9);
}

TEST(Cost, AStopFillPaysTheCostToo)
{
    const BacktestResult r = runScript({flat(1, 100), bar(2, 100, 100, 80, 95)},
                                       {{openOrder(Direction::Long, 1, 90.0)}}, 1.0);
    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 89.1);            // the stop at 90, less 1%
}

TEST(Cost, ATargetFillPaysTheCostToo)
{
    const BacktestResult r = runScript({flat(1, 100), bar(2, 100, 130, 100, 105)},
                                       {{openOrder(Direction::Long, 1, std::nullopt, 120.0)}}, 1.0);
    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 118.8);           // the target at 120, less 1%
}

TEST(Cost, APartialClosePaysTheCost)
{
    const BacktestResult r = runScript({flat(1, 100), flat(2, 110)},
                                       {{openOrder(Direction::Long, 10)}, {closePartOrder(1, 4)}}, 1.0);
    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 108.9);
    EXPECT_NEAR(r.closedTrades[0].pnl, 4 * (108.9 - 101.0), 1e-9);
}

TEST(Cost, NoCostIsTheDefault)
{
    Script s({{openOrder(Direction::Long, 10)}, {closeOrder(1)}});
    const BacktestResult r = runBacktest(series({flat(1, 100), flat(2, 110)}), s, kCash);
    EXPECT_DOUBLE_EQ(r.finalEquity, kCash + 100.0);
}

// ---------- the several-asset backtester and sleeves ----------

TEST(Cost, TheMultiBacktesterChargesItOnBothSides)
{
    const BacktestResult r = runMultiScript({flat(1, 100), flat(2, 110)},
                                            {{openOrder(Direction::Long, 10)}, {closeOrder(1)}}, 1.0);
    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.entryPrice, 101.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 108.9);
}

TEST(Cost, ItComesOnTopOfASpread)
{
    const BacktestResult r = runMultiScript({flat(1, 100), flat(2, 110)},
                                            {{openOrder(Direction::Long, 10)}, {closeOrder(1)}}, 1.0, {2.0});
    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.entryPrice, 101.0 * 1.01);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 109.0 * 0.99);
}

TEST(Cost, TheMultiBacktesterChargesAShortAndAStop)
{
    const BacktestResult r = runMultiScript({flat(1, 100), bar(2, 100, 120, 100, 105)},
                                            {{openOrder(Direction::Short, 1, 110.0)}}, 1.0);
    ASSERT_EQ(r.closedTrades.size(), 1u);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].trade.entryPrice, 99.0);
    EXPECT_DOUBLE_EQ(r.closedTrades[0].exitPrice, 111.1);
}

TEST(Cost, SleevesPassItOn)
{
    std::vector<Sleeve> sleeves;
    Sleeve sleeve;
    sleeve.name = "one";
    sleeve.symbols = {"A"};
    sleeve.cash = kCash;
    sleeve.strategy = std::make_unique<SingleAssetAdapter>(
        std::make_unique<Script>(std::vector<std::vector<Order>>{{openOrder(Direction::Long, 10)}, {closeOrder(1)}}));
    sleeves.push_back(std::move(sleeve));
    const SleeveResult r = runSleeves(align({series({flat(1, 100), flat(2, 110)})}), sleeves, {}, {}, 1.0);
    EXPECT_NEAR(r.combined.finalEquity, kCash + 79.0, 1e-9);
}

// ---------- the jobs ----------

class CostJobTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        dir_ = fs::temp_directory_path() / (std::string("cost_test_") + info->name());
        fs::remove_all(dir_);
        fs::create_directories(dir_);
        writeSixBars(dir_ / "six.txt");                         // closes 100, 110, ... 150
        registerRoundTrip(registry_);                           // buys at 100, sells at 130
        registerScaledHold(registry_);
    }
    void TearDown() override { fs::remove_all(dir_); }

    RunSpec runSpec(double costPct) const
    {
        RunSpec s;
        s.strategy = "round_trip";
        s.dataset = "six.txt";
        s.cash = 1000;
        s.costPct = costPct;
        return s;
    }

    SweepSpec sweepSpec(double costPct) const
    {
        SweepSpec s;
        s.strategy = "scaled_hold";
        s.dataset = "six.txt";
        s.axes = {{"size", 1, 2, 1}, {"delay", 0, 1, 1}};
        s.metric = "total-return";
        s.radius = 1;
        s.nullRuns = 2;
        s.block = 1;
        s.cash = 1000;
        s.note = "test";
        s.costPct = costPct;
        return s;
    }

    PortfolioSpec portfolioSpec(double costPct) const
    {
        PortfolioSpec s;
        PortfolioSleeve sleeve;
        sleeve.name = "one";
        sleeve.dataset = "six.txt";
        sleeve.strategy = "round_trip";
        sleeve.cash = 1000;
        s.sleeves = {sleeve};
        s.costPct = costPct;
        return s;
    }

    std::string dir() const { return dir_.string(); }

    fs::path dir_;
    StrategyRegistry registry_;
};

TEST_F(CostJobTest, ARunUsesIt)
{
    EXPECT_NEAR(runJob(registry_, dir(), runSpec(0)).result.finalEquity, 1030.0, 1e-9);
    EXPECT_NEAR(runJob(registry_, dir(), runSpec(1)).result.finalEquity, 1000.0 + 128.7 - 101.0, 1e-9);
}

TEST_F(CostJobTest, ASweepUsesIt)
{
    // the first cell is size 1, delay 0: bought at 100 and still held at 150
    EXPECT_NEAR(runSweep(registry_, dir(), sweepSpec(0)).values[0], 0.050, 1e-9);
    EXPECT_NEAR(runSweep(registry_, dir(), sweepSpec(1)).values[0], 0.049, 1e-9);
}

TEST_F(CostJobTest, ASweepChargesItsShuffledCopiesToo)
{
    // With a cost of 90% every buy costs nearly double, so no copy can make money and no cell passes a threshold of 0.
    const SweepOutput out = runSweep(registry_, dir(), sweepSpec(90));
    ASSERT_EQ(out.nullPass.size(), 2u);
    EXPECT_EQ(out.nullPass[0], 0.0);
    EXPECT_EQ(out.nullPass[1], 0.0);
    EXPECT_GT(runSweep(registry_, dir(), sweepSpec(0)).nullPass[0], 0.0);
}

TEST_F(CostJobTest, APortfolioUsesIt)
{
    EXPECT_NEAR(runPortfolio(registry_, dir(), portfolioSpec(0)).result.combined.finalEquity, 1030.0, 1e-9);
    EXPECT_NEAR(runPortfolio(registry_, dir(), portfolioSpec(1)).result.combined.finalEquity, 1000.0 + 128.7 - 101.0, 1e-9);
}

TEST_F(CostJobTest, ACostOutsideZeroToAHundredIsRefused)
{
    for (double bad : {-0.1, 100.0, 250.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()})
    {
        EXPECT_THROW(validateSpec(registry_, dir(), runSpec(bad)), std::invalid_argument) << bad;
        EXPECT_THROW(validateSweepSpec(registry_, dir(), sweepSpec(bad)), std::invalid_argument) << bad;
        EXPECT_THROW(validatePortfolioSpec(registry_, dir(), portfolioSpec(bad)), std::invalid_argument) << bad;
    }
    EXPECT_NO_THROW(validateSpec(registry_, dir(), runSpec(99.9)));
    EXPECT_NO_THROW(validateSweepSpec(registry_, dir(), sweepSpec(99.9)));
    EXPECT_NO_THROW(validatePortfolioSpec(registry_, dir(), portfolioSpec(99.9)));
}

TEST_F(CostJobTest, TheRunRequestCarriesIt)
{
    json request = {{"strategy", "round_trip"}, {"dataset", "six.txt"}};
    EXPECT_EQ(runSpecFromJson(request).costPct, 0.0);
    request["costPct"] = 0.25;
    EXPECT_EQ(runSpecFromJson(request).costPct, 0.25);
    EXPECT_EQ(toJson(runSpecFromJson(request)).at("costPct"), 0.25);
    request["costPct"] = "1";
    EXPECT_THROW(runSpecFromJson(request), std::invalid_argument);
}

TEST_F(CostJobTest, TheSweepRequestCarriesIt)
{
    json request = toJson(sweepSpec(0.25));
    EXPECT_EQ(request.at("costPct"), 0.25);
    EXPECT_EQ(sweepSpecFromJson(request).costPct, 0.25);
    request.erase("costPct");
    EXPECT_EQ(sweepSpecFromJson(request).costPct, 0.0);
    request["costPct"] = "1";
    EXPECT_THROW(sweepSpecFromJson(request), std::invalid_argument);
}

TEST_F(CostJobTest, ThePortfolioRequestCarriesIt)
{
    json request = toJson(portfolioSpec(0.25));
    request["sleeves"][0].erase("datasets");
    EXPECT_EQ(request.at("costPct"), 0.25);
    EXPECT_EQ(portfolioSpecFromJson(request).costPct, 0.25);
    request.erase("costPct");
    EXPECT_EQ(portfolioSpecFromJson(request).costPct, 0.0);
    request["costPct"] = "1";
    EXPECT_THROW(portfolioSpecFromJson(request), std::invalid_argument);
}
