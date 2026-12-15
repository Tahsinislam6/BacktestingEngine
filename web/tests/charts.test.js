import { describe, it, expect } from 'vitest';
import { toCandles, hasVolume } from '../src/lib/charts.js';
import { getBars } from '../src/lib/api.js';

const data = (over = {}) => ({
  dataset: 'x.txt',
  timestamps: [1577836800000, 1577923200000, 1578009600000],
  open: [10, 11, 12], high: [12, 13, 14], low: [9, 10, 11], close: [11, 12, 11.5], volume: [100, 200, 0],
  ...over,
});

describe('toCandles', () => {
  it('turns the columns into one candle per bar, with the time in seconds', () => {
    const { candles } = toCandles(data());
    expect(candles).toHaveLength(3);
    expect(candles[0]).toEqual({ time: 1577836800, open: 10, high: 12, low: 9, close: 11 });
    expect(candles[2].time).toBe(1578009600);
  });

  it('gives a volume bar per bar, coloured by whether the bar closed up or down', () => {
    const { volumes } = toCandles(data());
    expect(volumes.map((v) => v.value)).toEqual([100, 200, 0]);
    expect(volumes.map((v) => v.time)).toEqual([1577836800, 1577923200, 1578009600]);
    expect(volumes[0].color).not.toBe(volumes[2].color);      // up (11 >= 10) and down (11.5 < 12)
    expect(volumes[0].color).toBe(volumes[1].color);
  });

  it('keeps only the first bar of a repeated time, and drops a bar that goes back in time', () => {
    const d = data({ timestamps: [1000000, 1000000, 3000000], close: [1, 2, 3] });
    const { candles } = toCandles(d);
    expect(candles.map((c) => c.close)).toEqual([1, 3]);
    const back = toCandles(data({ timestamps: [3000000, 2000000, 4000000], close: [1, 2, 3] })).candles;
    expect(back.map((c) => c.close)).toEqual([1, 3]);
  });

  it('skips a bar with a value that is not a number', () => {
    const { candles, volumes } = toCandles(data({ close: [11, null, 11.5] }));
    expect(candles.map((c) => c.time)).toEqual([1577836800, 1578009600]);
    expect(volumes).toHaveLength(2);
  });

  it('is empty for no bars', () => {
    expect(toCandles(data({ timestamps: [], open: [], high: [], low: [], close: [], volume: [] }))).toEqual({ candles: [], volumes: [] });
  });
});

describe('hasVolume', () => {
  it('is true when any bar has a volume', () => {
    expect(hasVolume(data())).toBe(true);
  });
  it('is false when every volume is 0 (a file with no volume column)', () => {
    expect(hasVolume(data({ volume: [0, 0, 0] }))).toBe(false);
  });
});

describe('getBars', () => {
  it('asks the server for the bars of a dataset with a layout', async () => {
    const calls = [];
    globalThis.fetch = async (path, init) => {
      calls.push([path, JSON.parse(init.body), init.method]);
      return { ok: true, status: 200, json: async () => data() };
    };
    const got = await getBars('x.txt', 'stooq');
    expect(calls).toEqual([['/api/bars', { dataset: 'x.txt', layout: 'stooq' }, 'POST']]);
    expect(got.close).toEqual([11, 12, 11.5]);
  });
});
