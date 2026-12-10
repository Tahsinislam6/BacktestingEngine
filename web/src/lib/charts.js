// Turns the columns the server sends for a dataset into what the price chart draws.

const UP = 'rgba(25, 158, 112, 0.5)';
const DOWN = 'rgba(255, 106, 69, 0.5)';

// One candle and one volume bar per bar. The chart wants the time in seconds and strictly increasing, so a bar that repeats
// or goes back in time is left out (the first one stays), and so is a bar with a value that is not a number.
export function toCandles(data) {
  const candles = [];
  const volumes = [];
  let last = -Infinity;
  for (let i = 0; i < data.timestamps.length; i++) {
    const time = Math.floor(data.timestamps[i] / 1000);
    const values = [data.open[i], data.high[i], data.low[i], data.close[i]];
    if (!(time > last) || !values.every((v) => typeof v === 'number' && Number.isFinite(v))) continue;
    last = time;
    candles.push({ time, open: values[0], high: values[1], low: values[2], close: values[3] });
    volumes.push({ time, value: data.volume[i] ?? 0, color: values[3] >= values[0] ? UP : DOWN });
  }
  return { candles, volumes };
}

// Whether the file has a volume at all (a file without a volume column reads as all zeros).
export function hasVolume(data) {
  return data.volume.some((v) => v > 0);
}
