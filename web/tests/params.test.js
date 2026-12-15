import { describe, it, expect } from 'vitest';
import { defaultParams, paramError, buildRequest, costError } from '../src/lib/params.js';
import { buildSweepRequest } from '../src/lib/sweep.js';
import { buildPortfolioRequest } from '../src/lib/portfolio.js';

const schema = {
  name: 'demo',
  params: [
    { name: 'lookback', default: 20, min: 2, max: 200, integer: true, description: '' },
    { name: 'fraction', default: 0.5, min: 0, max: 1, integer: false, description: '' },
  ],
};

describe('params', () => {
  it('defaultParams gives every default, as text for the inputs', () => {
    expect(defaultParams(schema)).toEqual({ lookback: '20', fraction: '0.5' });
    expect(defaultParams({ name: 'x', params: [] })).toEqual({});
    expect(defaultParams(null)).toEqual({});
  });
  it('paramError accepts values inside the limits, including the limits', () => {
    const [lookback, fraction] = schema.params;
    expect(paramError(lookback, '20')).toBe(null);
    expect(paramError(lookback, '2')).toBe(null);
    expect(paramError(lookback, '200')).toBe(null);
    expect(paramError(fraction, '0')).toBe(null);
    expect(paramError(fraction, '1')).toBe(null);
    expect(paramError(fraction, '0.25')).toBe(null);
  });
  it('paramError explains what is wrong', () => {
    const [lookback, fraction] = schema.params;
    expect(paramError(lookback, '')).toMatch(/number/i);
    expect(paramError(lookback, 'abc')).toMatch(/number/i);
    expect(paramError(lookback, '1')).toMatch(/2.*200/);
    expect(paramError(lookback, '201')).toMatch(/2.*200/);
    expect(paramError(lookback, '20.5')).toMatch(/whole/i);
    expect(paramError(fraction, '-0.1')).toMatch(/0.*1/);
    expect(paramError(fraction, 'Infinity')).toMatch(/number/i);
  });
  it('buildRequest makes the body the API expects, with numbers not text', () => {
    const body = buildRequest({
      strategy: 'demo',
      dataset: 'x.txt',
      params: { lookback: '30', fraction: '0.5' },
      cash: '5000',
      periodsPerYear: '365',
    });
    expect(body).toEqual({
      costPct: 0,
      strategy: 'demo',
      dataset: 'x.txt',
      params: { lookback: 30, fraction: 0.5 },
      cash: 5000,
      periodsPerYear: 365,
      layout: 'auto',
    });
  });
  it('buildRequest sends the chosen layout, and auto when there is none', () => {
    const form = { strategy: 'demo', dataset: 'x.txt', params: {}, cash: '1', periodsPerYear: '260' };
    expect(buildRequest({ ...form, layout: 'stooq' }).layout).toBe('stooq');
    expect(buildRequest({ ...form, layout: '' }).layout).toBe('auto');
    expect(buildRequest(form).layout).toBe('auto');
  });
});

describe('the trading cost', () => {
  const form = { strategy: 'demo', dataset: 'x.txt', params: {}, cash: '1', periodsPerYear: '260' };

  it('is sent as a number, and is 0 when not given', () => {
    expect(buildRequest({ ...form, costPct: '0.25' }).costPct).toBe(0.25);
    expect(buildRequest(form).costPct).toBe(0);
  });

  it('goes into a sweep and a portfolio request too', () => {
    expect(buildSweepRequest({ ...form, axes: [], note: '', costPct: '0.1' }).costPct).toBe(0.1);
    expect(buildSweepRequest({ ...form, axes: [], note: '' }).costPct).toBe(0);
    expect(buildPortfolioRequest({ sleeves: [], periodsPerYear: '260', costPct: '0.5' }).costPct).toBe(0.5);
    expect(buildPortfolioRequest({ sleeves: [], periodsPerYear: '260' }).costPct).toBe(0);
  });

  it('must be a number from 0 up to (not including) 100', () => {
    for (const good of ['0', '0.05', '1', '99.9']) expect(costError(good)).toBeNull();
    for (const bad of ['', ' ', 'abc', '-0.1', '100', '250', 'Infinity']) expect(costError(bad)).toBeTruthy();
  });
});
