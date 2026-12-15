import { describe, it, expect } from 'vitest';
import {
  newSleeve, sleeveErrors, portfolioError, totalCash, buildPortfolioRequest, summaryRows, stackedSeries, toggleDataset, setDatasets, matchingDatasets, MAX_SLEEVES, MAX_DATASETS,
  datasetsOf, assetName, hasMultiAsset,
} from '../src/lib/portfolio.js';

const strategies = [
  { name: 'buy_and_hold', params: [{ name: 'fraction', default: 1, min: 0, max: 1, integer: false, description: '' }] },
  {
    name: 'inertia_breakout',
    params: [
      { name: 'lookback', default: 35, min: 1, max: 500, integer: true, description: '' },
      { name: 'allowance', default: 5, min: 1, max: 100, integer: true, description: '' },
    ],
  },
];
const basket = {
  name: 'basket',
  multiAsset: true,
  params: [{ name: 'topN', default: 5, min: 1, max: 50, integer: true, description: '' }],
};
const datasets = ['btc.v.txt', 'eth.v.txt'];

describe('newSleeve', () => {
  it('starts from the first dataset and strategy with default parameters', () => {
    const s = newSleeve(strategies, datasets, []);
    expect(s.dataset).toBe('btc.v.txt');
    expect(s.strategy).toBe('buy_and_hold');
    expect(s.params).toEqual({ fraction: '1' });
    expect(s.name).toBe('BTC');
    expect(s.cash).toBe('1000');
    expect(s.layout).toBe('auto');
  });
  it('names it after the dataset and keeps names unique', () => {
    expect(newSleeve(strategies, datasets, ['BTC']).name).toBe('BTC_2');
    expect(newSleeve(strategies, datasets, ['BTC', 'BTC_2']).name).toBe('BTC_3');
  });
  it('can be given a dataset and a strategy', () => {
    const s = newSleeve(strategies, datasets, [], { dataset: 'eth.v.txt', strategy: 'inertia_breakout' });
    expect(s.name).toBe('ETH');
    expect(s.params).toEqual({ lookback: '35', allowance: '5' });
  });
  it('copes with no datasets or strategies yet', () => {
    const s = newSleeve([], [], []);
    expect(s.dataset).toBe('');
    expect(s.strategy).toBe('');
    expect(s.params).toEqual({});
  });
});

describe('sleeveErrors', () => {
  const good = { name: 'BTC', dataset: 'btc.v.txt', strategy: 'inertia_breakout', params: { lookback: '35', allowance: '5' }, cash: '3000' };
  it('is null for a good sleeve', () => expect(sleeveErrors(good, strategies, ['ETH'])).toBe(null));
  it('says what is wrong with each field', () => {
    expect(sleeveErrors({ ...good, name: '  ' }, strategies, [])?.name).toMatch(/name/i);
    expect(sleeveErrors({ ...good, name: 'x'.repeat(41) }, strategies, [])?.name).toMatch(/40/);
    expect(sleeveErrors({ ...good, name: 'ETH' }, strategies, ['ETH'])?.name).toMatch(/already/i);
    expect(sleeveErrors({ ...good, cash: '0' }, strategies, [])?.cash).toMatch(/above 0/);
    expect(sleeveErrors({ ...good, cash: 'abc' }, strategies, [])?.cash).toMatch(/above 0/);
    expect(sleeveErrors({ ...good, dataset: '' }, strategies, [])?.dataset).toMatch(/dataset/i);
    expect(sleeveErrors({ ...good, params: { lookback: '0', allowance: '5' } }, strategies, [])?.params.lookback).toMatch(/1.*500/);
    expect(sleeveErrors({ ...good, params: { lookback: '35', allowance: '5.5' } }, strategies, [])?.params.allowance).toMatch(/whole/i);
  });
  it('only reports the fields that are wrong', () => {
    const e = sleeveErrors({ ...good, cash: '-1' }, strategies, []);
    expect(Object.keys(e)).toEqual(['cash']);
  });
});

describe('portfolioError', () => {
  it('needs at least one sleeve and at most 50', () => {
    expect(portfolioError([], '260')).toMatch(/one sleeve/i);
    expect(portfolioError(new Array(MAX_SLEEVES + 1).fill({}), '260')).toMatch(/50/);
    expect(portfolioError([{}], '260')).toBe(null);
  });
  it('checks bars per year', () => {
    expect(portfolioError([{}], '0')).toMatch(/bars per year/i);
    expect(portfolioError([{}], 'x')).toMatch(/bars per year/i);
  });
});

describe('totalCash', () => {
  it('adds the cash of every sleeve, ignoring bad entries', () => {
    expect(totalCash([{ cash: '3000' }, { cash: '5000' }, { cash: '2000' }, { cash: '500' }])).toBe(10500);
    expect(totalCash([{ cash: '100' }, { cash: 'x' }, { cash: '' }])).toBe(100);
    expect(totalCash([])).toBe(0);
  });
});

describe('buildPortfolioRequest', () => {
  it('makes the body the API expects, with numbers not text', () => {
    const body = buildPortfolioRequest({
      sleeves: [
        { name: 'BTC', dataset: 'btc.v.txt', strategy: 'inertia_breakout', params: { lookback: '35', allowance: '5' }, cash: '3000' },
        { name: 'ETH', dataset: 'eth.v.txt', strategy: 'buy_and_hold', params: { fraction: '1' }, cash: '5000', layout: 'stooq' },
      ],
      commonPeriodOnly: true,
      periodsPerYear: '365',
    });
    expect(body).toEqual({
      costPct: 0,
      sleeves: [
        { name: 'BTC', dataset: 'btc.v.txt', strategy: 'inertia_breakout', params: { lookback: 35, allowance: 5 }, cash: 3000, layout: 'auto' },
        { name: 'ETH', dataset: 'eth.v.txt', strategy: 'buy_and_hold', params: { fraction: 1 }, cash: 5000, layout: 'stooq' },
      ],
      commonPeriodOnly: true,
      periodsPerYear: 365,
    });
  });
  it('trims names', () => {
    const body = buildPortfolioRequest({
      sleeves: [{ name: '  BTC ', dataset: 'a', strategy: 'b', params: {}, cash: '1' }], commonPeriodOnly: false, periodsPerYear: '260',
    });
    expect(body.sleeves[0].name).toBe('BTC');
  });
});

const result = {
  timestamps: [1000, 2000, 3000],
  sleeves: [
    { name: 'A', dataset: 'a.txt', strategy: 's', cash: 100, finalEquity: 130, equity: [100, 110, 130], metrics: { totalReturn: 0.3, cagr: 1, maxDrawdown: 0.1, mar: 10, sharpe: 2, trades: 3, winRate: 0.5 } },
    { name: 'B', dataset: 'b.txt', strategy: 's', cash: 50, finalEquity: 45, equity: [50, 48, 45], metrics: { totalReturn: -0.1, cagr: -0.5, maxDrawdown: 0.1, mar: -5, sharpe: -1, trades: 1, winRate: 0 } },
  ],
  combined: { cash: 150, finalEquity: 175, equity: [150, 158, 175], metrics: { totalReturn: 175 / 150 - 1, cagr: 0.4, maxDrawdown: 0.02, mar: 20, sharpe: 3, trades: 4, winRate: 0.4 } },
};

describe('summaryRows', () => {
  it('has one row per sleeve and then the portfolio', () => {
    const rows = summaryRows(result);
    expect(rows.map((r) => r.name)).toEqual(['A', 'B', 'PORTFOLIO']);
    expect(rows[0]).toMatchObject({ cash: 100, finalEquity: 130, totalReturn: 0.3, trades: 3, total: false });
    expect(rows[2]).toMatchObject({ cash: 150, finalEquity: 175, trades: 4, total: true });
    expect(rows[1].dataset).toBe('b.txt');
    expect(rows[2].dataset).toBe('');
  });
});

describe('stackedSeries', () => {
  it('gives one [time, equity] series per sleeve, in order, that add up to the combined curve', () => {
    const series = stackedSeries(result);
    expect(series.map((s) => s.name)).toEqual(['A', 'B']);
    expect(series[0].data).toEqual([[1000, 100], [2000, 110], [3000, 130]]);
    const summed = series[0].data.map((p, i) => p[1] + series[1].data[i][1]);
    expect(summed).toEqual(result.combined.equity);
  });
});

// Every sleeve numbers its own trades from 1, so a portfolio's trade list has repeated ids; a list drawn with the id as its
// key would crash ("each_key_duplicate") the moment such a result arrived.

describe('sleeves with a multi-asset strategy', () => {
  const withBasket = [...strategies, basket];

  it('start with the chosen dataset as the only entry of the list', () => {
    const s = newSleeve(withBasket, datasets, [], { dataset: 'eth.v.txt', strategy: 'basket' });
    expect(s.datasets).toEqual(['eth.v.txt']);
    expect(s.params).toEqual({ topN: '5' });
  });

  it('need at least one dataset in the list, whatever the single dataset says', () => {
    const sleeve = { name: 'MIX', dataset: 'btc.v.txt', datasets: [], strategy: 'basket', params: { topN: '5' }, cash: '1000' };
    expect(sleeveErrors(sleeve, withBasket, [])?.datasets).toMatch(/dataset/i);
    expect(sleeveErrors({ ...sleeve, datasets: ['btc.v.txt', 'eth.v.txt'] }, withBasket, [])).toBe(null);
  });

  it('do not need the single dataset', () => {
    const sleeve = { name: 'MIX', dataset: '', datasets: ['a.txt'], strategy: 'basket', params: { topN: '5' }, cash: '1000' };
    expect(sleeveErrors(sleeve, withBasket, [])).toBe(null);
  });

  it('send datasets and no dataset; a single-asset sleeve sends dataset and no datasets', () => {
    const body = buildPortfolioRequest({
      sleeves: [
        { name: 'MIX', dataset: 'btc.v.txt', datasets: ['a.txt', 'b.txt'], strategy: 'basket', params: { topN: '5' }, cash: '1000', layout: 'auto' },
        { name: 'BTC', dataset: 'btc.v.txt', datasets: ['stale.txt'], strategy: 'buy_and_hold', params: { fraction: '1' }, cash: '1000' },
      ],
      commonPeriodOnly: false,
      periodsPerYear: '260',
      strategies: withBasket,
    });
    expect(body.sleeves[0]).toEqual({ name: 'MIX', datasets: ['a.txt', 'b.txt'], strategy: 'basket', params: { topN: 5 }, cash: 1000, layout: 'auto' });
    expect(body.sleeves[1]).toEqual({ name: 'BTC', dataset: 'btc.v.txt', strategy: 'buy_and_hold', params: { fraction: 1 }, cash: 1000, layout: 'auto' });
  });
});

describe('datasetsOf', () => {
  it('is the list for a multi-asset sleeve and the one dataset otherwise', () => {
    expect(datasetsOf({ dataset: '', datasets: ['a', 'b'] })).toEqual(['a', 'b']);
    expect(datasetsOf({ dataset: 'a' })).toEqual(['a']);
    expect(datasetsOf({ dataset: 'a', datasets: [] })).toEqual(['a']);
  });
});

describe('summaryRows with multi-asset sleeves', () => {
  it('shows the list of datasets', () => {
    const rows = summaryRows({
      ...result,
      sleeves: [{ ...result.sleeves[0], dataset: '', datasets: ['a.txt', 'b.txt'] }, result.sleeves[1]],
    });
    expect(rows[0].dataset).toBe('a.txt, b.txt');
    expect(rows[1].dataset).toBe('b.txt');
  });
});

describe('assetName and hasMultiAsset', () => {
  const r = { assets: ['A', 'mix/up.txt', 'mix/late.txt'], spec: { sleeves: [{ datasets: [] }, { datasets: ['up.txt', 'late.txt'] }] } };
  it('names the asset of a trade from the result list', () => {
    expect(assetName(r, { asset: 2 })).toBe('mix/late.txt');
    expect(assetName(r, { asset: 7 })).toBe('');
    expect(assetName({}, { asset: 0 })).toBe('');
  });
  it('knows whether any sleeve trades several datasets', () => {
    expect(hasMultiAsset(r.spec)).toBe(true);
    expect(hasMultiAsset({ sleeves: [{ dataset: 'a' }, { dataset: 'b', datasets: [] }] })).toBe(false);
  });
});

describe('a parameter that picks one of the sleeve\'s datasets', () => {
  const picker = {
    name: 'picker', multiAsset: true,
    params: [
      { name: 'rest', default: 0, min: 0, max: 49, integer: true, asset: true },
      { name: 'size', default: 1, min: 0, max: 9, integer: true, asset: false },
    ],
  };
  const all = ['a.csv', 'b.csv', 'c.csv', 'd.csv'];
  const sleeve = (datasets, rest) => ({ datasets, params: { rest, size: '3' } });

  it('keeps pointing at the same dataset when another is ticked before it', () => {
    const next = toggleDataset(sleeve(['b.csv', 'c.csv'], '1'), 'a.csv', true, all, picker);
    expect(next.datasets).toEqual(['a.csv', 'b.csv', 'c.csv']);
    expect(next.params).toEqual({ rest: '2', size: '3' });
  });

  it('keeps pointing at the same dataset when an earlier one is unticked', () => {
    const next = toggleDataset(sleeve(['a.csv', 'b.csv', 'c.csv'], '2'), 'a.csv', false, all, picker);
    expect(next.datasets).toEqual(['b.csv', 'c.csv']);
    expect(next.params.rest).toBe('1');
  });

  it('falls back to the first dataset when its own is unticked', () => {
    const next = toggleDataset(sleeve(['a.csv', 'b.csv', 'c.csv'], '2'), 'c.csv', false, all, picker);
    expect(next.params.rest).toBe('0');
  });

  it('leaves a strategy without such a parameter alone', () => {
    const next = toggleDataset(sleeve(['b.csv'], '0'), 'a.csv', true, all, { params: [{ name: 'size' }] });
    expect(next.datasets).toEqual(['a.csv', 'b.csv']);
    expect(next.params).toEqual({ rest: '0', size: '3' });
  });

  it('is an error when it points past the chosen datasets', () => {
    const base = { name: 'p', strategy: 'picker', cash: '1', datasets: ['a.csv', 'b.csv'] };
    expect(sleeveErrors({ ...base, params: { rest: '1', size: '1' } }, [picker], [])).toBeNull();
    expect(sleeveErrors({ ...base, params: { rest: '2', size: '1' } }, [picker], []).params.rest).toBeTruthy();
  });
});

describe('ticking many datasets at once', () => {
  const picker = {
    name: 'picker', multiAsset: true,
    params: [{ name: 'rest', default: 0, min: 0, max: 999, integer: true, asset: true }, { name: 'size', default: 1, min: 0, max: 9, integer: true }],
  };
  const all = ['a.csv', 'b.csv', 'c.csv', 'd.csv'];
  const sleeve = (datasets, rest) => ({ datasets, params: { rest, size: '3' } });

  it('adds several datasets in the order of the full list', () => {
    const next = setDatasets(sleeve(['b.csv'], '0'), ['d.csv', 'a.csv'], true, all, picker);
    expect(next.datasets).toEqual(['a.csv', 'b.csv', 'd.csv']);
  });

  it('removes several datasets', () => {
    const next = setDatasets(sleeve(['a.csv', 'b.csv', 'c.csv', 'd.csv'], '3'), ['a.csv', 'b.csv'], false, all, picker);
    expect(next.datasets).toEqual(['c.csv', 'd.csv']);
  });

  it('keeps an asset parameter on the same dataset', () => {
    expect(setDatasets(sleeve(['b.csv'], '0'), ['a.csv'], true, all, picker).params.rest).toBe('1');
    expect(setDatasets(sleeve(['a.csv', 'b.csv', 'c.csv'], '2'), ['a.csv', 'b.csv'], false, all, picker).params.rest).toBe('0');
    expect(setDatasets(sleeve(['a.csv', 'c.csv'], '1'), ['c.csv'], false, all, picker).params.rest).toBe('0');
  });

  it('ticks and unticks a thousand', () => {
    const many = Array.from({ length: 1000 }, (_, i) => `s${i}.csv`);
    const next = setDatasets(sleeve([], '0'), many, true, many, picker);
    expect(next.datasets).toHaveLength(1000);
    expect(setDatasets(next && sleeve(next.datasets, '0'), many, false, many, picker).datasets).toEqual([]);
  });

  it('is what toggleDataset does for one', () => {
    expect(toggleDataset(sleeve(['b.csv'], '0'), 'a.csv', true, all, picker)).toEqual(setDatasets(sleeve(['b.csv'], '0'), ['a.csv'], true, all, picker));
  });
});

describe('matchingDatasets', () => {
  const all = ['AAPL.csv', 'msft.csv', 'GOOG.csv', 'AMZN.csv'];
  it('keeps the names that contain the text, ignoring case', () => {
    expect(matchingDatasets(all, 'a')).toEqual(['AAPL.csv', 'AMZN.csv']);
    expect(matchingDatasets(all, 'MSFT')).toEqual(['msft.csv']);
  });
  it('keeps everything for blank text', () => {
    expect(matchingDatasets(all, '')).toEqual(all);
    expect(matchingDatasets(all, '  ')).toEqual(all);
  });
  it('can match nothing', () => {
    expect(matchingDatasets(all, 'zzz')).toEqual([]);
  });
});

describe('at most 1000 datasets in a sleeve', () => {
  const basket2 = { name: 'basket', multiAsset: true, params: [] };
  const base = { name: 'p', strategy: 'basket', cash: '1', params: {} };
  it('allows 1000 and refuses 1001', () => {
    expect(MAX_DATASETS).toBe(1000);
    expect(sleeveErrors({ ...base, datasets: new Array(1000).fill('a') }, [basket2], [])).toBeNull();
    expect(sleeveErrors({ ...base, datasets: new Array(1001).fill('a') }, [basket2], []).datasets).toMatch(/1000/);
  });
});
