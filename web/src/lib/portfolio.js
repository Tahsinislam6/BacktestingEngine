// The portfolio screens' logic that is not drawing: new sleeves with sensible starting values, checking a sleeve as you type
// (the server checks again), the request body, and turning a result into table rows and chart series.

import { defaultParams, paramError } from './params.js';
import { toPoints } from './series.js';

export const MAX_SLEEVES = 50;
export const MAX_DATASETS = 1000;     // datasets in one sleeve
export const MAX_NAME_LENGTH = 40;

// A new sleeve. It starts on the first dataset and strategy (or the ones given) with default parameters, named after its
// dataset ("btc.v.txt" -> "BTC"), with a number added if that name is taken.
// A sleeve with a multi-asset strategy trades the datasets in `datasets`; any other sleeve trades the one `dataset`. A sleeve keeps
// both fields so that switching strategy does not lose the choice made for the other kind.
export function newSleeve(strategies, datasets, usedNames, { dataset, strategy } = {}) {
  const chosenDataset = dataset ?? datasets[0] ?? '';
  const chosenStrategy = strategy ?? strategies[0]?.name ?? '';
  const base = chosenDataset ? chosenDataset.split('.')[0].toUpperCase() : 'SLEEVE';
  let name = base;
  for (let n = 2; usedNames.includes(name); n++) name = `${base}_${n}`;
  return {
    name,
    dataset: chosenDataset,
    datasets: chosenDataset ? [chosenDataset] : [],
    strategy: chosenStrategy,
    params: defaultParams(strategies.find((s) => s.name === chosenStrategy)),
    cash: '1000',
    layout: 'auto',
  };
}

// The sleeve's datasets and params after ticking (`on`) or unticking all of `names`; the datasets stay in the order of `all`.
// A parameter that picks an asset holds a position in that list, so it is moved to keep pointing at the same dataset
// (or to the first one, if its dataset was unticked).
export function setDatasets(sleeve, names, on, all, strategy) {
  const chosen = new Set(sleeve.datasets);
  for (const name of names) {
    if (on) chosen.add(name);
    else chosen.delete(name);
  }
  const datasets = all.filter((d) => chosen.has(d));
  const params = { ...sleeve.params };
  for (const p of strategy?.params ?? []) {
    if (!p.asset) continue;
    const picked = sleeve.datasets[Number(params[p.name])];
    params[p.name] = String(Math.max(0, datasets.indexOf(picked)));
  }
  return { datasets, params };
}

// The same for one dataset.
export function toggleDataset(sleeve, name, on, all, strategy) {
  return setDatasets(sleeve, [name], on, all, strategy);
}

// The dataset names that contain `text` (ignoring case); all of them for blank text.
export function matchingDatasets(all, text) {
  const wanted = text.trim().toLowerCase();
  return wanted === '' ? all : all.filter((d) => d.toLowerCase().includes(wanted));
}

// What is wrong with a sleeve, as { name?, dataset?, strategy?, cash?, params?: { param: message } }, or null if nothing.
// `otherNames` are the names of the other sleeves.
export function sleeveErrors(sleeve, strategies, otherNames) {
  const errors = {};
  const name = sleeve.name.trim();
  if (name === '') errors.name = 'Give the sleeve a name';
  else if (name.length > MAX_NAME_LENGTH) errors.name = `At most ${MAX_NAME_LENGTH} characters`;
  else if (otherNames.includes(name)) errors.name = 'This name is already used by another sleeve';

  const strategy = strategies.find((s) => s.name === sleeve.strategy);
  if (!strategy) errors.strategy = 'Choose a strategy';

  if (strategy?.multiAsset) {
    if (!sleeve.datasets || sleeve.datasets.length === 0) errors.datasets = 'Choose at least one dataset';
    else if (sleeve.datasets.length > MAX_DATASETS) errors.datasets = `At most ${MAX_DATASETS} datasets`;
  } else if (!sleeve.dataset) {
    errors.dataset = 'Choose a dataset';
  }

  const cash = Number(sleeve.cash);
  if (String(sleeve.cash).trim() === '' || !Number.isFinite(cash) || cash <= 0) errors.cash = 'Must be above 0';

  if (strategy) {
    const bad = {};
    for (const p of strategy.params) {
      let message = paramError(p, sleeve.params[p.name]);
      if (!message && p.asset && Number(sleeve.params[p.name]) >= (sleeve.datasets?.length ?? 0)) message = 'Choose a dataset';
      if (message) bad[p.name] = message;
    }
    if (Object.keys(bad).length > 0) errors.params = bad;
  }
  return Object.keys(errors).length > 0 ? errors : null;
}

// What is wrong with the portfolio as a whole, or null.
export function portfolioError(sleeves, periodsPerYear) {
  if (sleeves.length === 0) return 'Add at least one sleeve';
  if (sleeves.length > MAX_SLEEVES) return `At most ${MAX_SLEEVES} sleeves`;
  const ppy = Number(periodsPerYear);
  if (String(periodsPerYear).trim() === '' || !Number.isFinite(ppy) || ppy <= 0) return 'Bars per year must be above 0';
  return null;
}

// The sum of the sleeves' cash (entries that are not a positive number count as nothing).
export function totalCash(sleeves) {
  let total = 0;
  for (const s of sleeves) {
    const cash = Number(s.cash);
    if (String(s.cash).trim() !== '' && Number.isFinite(cash) && cash > 0) total += cash;
  }
  return total;
}

// The datasets a sleeve of a run's spec uses: its list, or its one dataset.
export function datasetsOf(sleeve) {
  if (sleeve.datasets && sleeve.datasets.length > 0) return sleeve.datasets;
  return sleeve.dataset ? [sleeve.dataset] : [];
}

// Whether any sleeve of a spec trades several datasets with one strategy.
export function hasMultiAsset(spec) {
  return (spec?.sleeves ?? []).some((s) => s.datasets && s.datasets.length > 0);
}

// The name of the asset a trade of a portfolio result was on ("" if the result does not say).
export function assetName(result, trade) {
  return result?.assets?.[trade.asset] ?? '';
}

// The body of POST /api/portfolios from the form's values (text) with numbers where numbers belong. A sleeve whose strategy
// is multi-asset sends `datasets`; any other sends `dataset`.
export function buildPortfolioRequest({ sleeves, commonPeriodOnly, periodsPerYear, strategies = [], costPct = 0 }) {
  return {
    sleeves: sleeves.map((s) => {
      const params = {};
      for (const [name, text] of Object.entries(s.params)) params[name] = Number(text);
      const multi = strategies.find((x) => x.name === s.strategy)?.multiAsset;
      const which = multi ? { datasets: [...(s.datasets ?? [])] } : { dataset: s.dataset };
      return { name: s.name.trim(), ...which, strategy: s.strategy, params, cash: Number(s.cash), layout: s.layout || 'auto' };
    }),
    commonPeriodOnly: !!commonPeriodOnly,
    periodsPerYear: Number(periodsPerYear),
    costPct: Number(costPct),
  };
}

// One row per sleeve and then one for the whole portfolio, for the results table.
export function summaryRows(result) {
  const row = (name, dataset, strategy, cash, finalEquity, m, total) => ({
    name, dataset, strategy, cash, finalEquity, total,
    totalReturn: m.totalReturn, cagr: m.cagr, maxDrawdown: m.maxDrawdown, mar: m.mar, sharpe: m.sharpe,
    trades: m.trades, winRate: m.winRate,
  });
  return [
    ...result.sleeves.map((s) => row(s.name, datasetsOf(s).join(', '), s.strategy, s.cash, s.finalEquity, s.metrics, false)),
    row('PORTFOLIO', '', '', result.combined.cash, result.combined.finalEquity, result.combined.metrics, true),
  ];
}

// One { name, data: [[time, equity], ...] } per sleeve, in order. Stacked, they add up to the combined curve.
export function stackedSeries(result) {
  return result.sleeves.map((s) => ({ name: s.name, data: toPoints(result.timestamps, s.equity) }));
}
