<script>
  import { pct, num, days, isNumber } from '../lib/format.js';

  let { metrics, finalEquity, cash } = $props();

  // label, text, the sign to colour by (or null), and a short explanation shown on hover.
  // The headline numbers sit beside the final equity; the cards are everything else.
  const headline = $derived([
    { label: 'CAGR', text: pct(metrics.cagr), sign: metrics.cagr, help: 'Compound annual growth rate' },
    { label: 'Max drawdown', text: pct(metrics.maxDrawdown), sign: null, help: 'The largest fall from a peak of the equity' },
    { label: 'MAR', text: num(metrics.mar), sign: null, help: 'CAGR divided by max drawdown' },
  ]);
  const cards = $derived([
    { label: 'Avg drawdown', text: pct(metrics.avgDrawdown), sign: null, help: 'The average of the deepest point of each fall from a peak' },
    { label: 'Max drawdown days', text: isNumber(metrics.maxDrawdownDays) ? num(metrics.maxDrawdownDays, 0) + ' d' : '—', sign: null, help: 'The longest time from a peak until the equity was back at it (or until the data ends), in calendar days' },
    { label: 'R²', text: num(metrics.rSquared), sign: null, help: 'How close the equity curve is to a straight line (1 = straight, whether rising or falling)' },
    { label: 'Sharpe', text: num(metrics.sharpe), sign: null, help: 'Return per unit of volatility (annualised)' },
    { label: 'Sortino', text: num(metrics.sortino), sign: null, help: 'Like Sharpe, but only downside volatility counts' },
    { label: 'Trades', text: String(metrics.trades), sign: null, help: 'Closed trades (open ones are not counted)' },
    { label: 'Win rate', text: metrics.trades > 0 ? pct(metrics.winRate) : '—', sign: null, help: 'Share of closed trades that made money' },
    { label: 'Profit factor', text: metrics.trades > 0 ? num(metrics.profitFactor) : '—', sign: null, help: 'Total won divided by total lost; — when there is nothing to divide' },
    { label: 'Expectancy', text: metrics.trades > 0 ? num(metrics.expectancy) : '—', sign: metrics.trades > 0 ? metrics.expectancy : null, help: 'Average profit per closed trade, in account money' },
    { label: 'Expectancy (R)', text: metrics.tradesWithRisk > 0 ? num(metrics.expectancyR) + ' R' : '—', sign: metrics.tradesWithRisk > 0 ? metrics.expectancyR : null, help: `Average profit in units of the initial risk (${metrics.tradesWithRisk} trades had a stop)` },
    { label: 'Avg holding', text: metrics.trades > 0 ? days(metrics.avgHoldingTime) : '—', sign: null, help: 'Average time a closed trade was open' },
  ]);
</script>

<div class="panel">
  <div class="summary">
    <div>
      <span class="muted small">Final equity</span>
      <div class="equity">
        <span class="big mono">{num(finalEquity, 2)}</span>
        <span class="mono change" class:pos={metrics.totalReturn > 0} class:neg={metrics.totalReturn < 0} title="Total return: final equity compared with the starting cash">
          {pct(metrics.totalReturn)}
        </span>
      </div>
      <span class="muted small">from {num(cash, 0)}</span>
    </div>
    <div class="headline">
      {#each headline as c (c.label)}
        <div class="stat" title={c.help}>
          <span class="label muted">{c.label}</span>
          <span class="value mono" class:pos={c.sign > 0} class:neg={c.sign < 0}>{c.text}</span>
        </div>
      {/each}
    </div>
  </div>

  <div class="grid">
    {#each cards as c (c.label)}
      <div class="stat" title={c.help}>
        <span class="label muted">{c.label}</span>
        <span class="value mono" class:pos={c.sign > 0} class:neg={c.sign < 0}>{c.text}</span>
      </div>
    {/each}
  </div>
</div>

<style>
  .summary { display: flex; align-items: center; justify-content: space-between; gap: 20px 32px; flex-wrap: wrap; }
  .equity { display: flex; align-items: baseline; gap: 10px; }
  .big { font-size: 36px; letter-spacing: -0.04em; line-height: 1.25; }
  .change { font-size: 13px; }
  .headline { display: flex; gap: 32px; }
  .grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(130px, 1fr)); gap: 16px 12px; margin-top: 16px; padding-top: 16px; border-top: 1px solid var(--border); }
  .stat { display: flex; flex-direction: column; gap: 2px; }
  .label { font-size: 12px; }
  .value { font-size: 15px; }
</style>
