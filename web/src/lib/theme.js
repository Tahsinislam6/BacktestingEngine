// The charts are drawn on a canvas, which cannot read the CSS variables of app.css, so their colours are repeated here.

export const COLORS = {
  panel: '#141414',
  panel2: '#1e1e1e',
  border: '#242424',
  grid: '#222222',
  text: '#ededed',
  muted: '#8a8a8a',
  accent: '#ff6a3d',
  bad: '#ff6a45',
  badFill: 'rgba(255, 106, 69, 0.18)',
};

// One colour per sleeve, in this order, cycling. Checked for colour-blind separation on the panel colour.
export const SERIES = ['#3987e5', '#d95926', '#199e70', '#c98500', '#d55181', '#0ca30c', '#9085e9', '#e66767'];

export const tooltipStyle = {
  backgroundColor: COLORS.panel2,
  borderColor: '#333333',
  borderRadius: 10,
  textStyle: { color: COLORS.text, fontSize: 12 },
};

// The dashed lines behind a chart.
export const gridLines = { lineStyle: { color: COLORS.grid, type: 'dashed' } };

// The bar under a chart for choosing the time range.
export const rangeSlider = {
  height: 22,
  bottom: 4,
  borderColor: 'transparent',
  backgroundColor: COLORS.panel2,
  fillerColor: 'rgba(255, 255, 255, 0.1)',
  dataBackground: { lineStyle: { color: '#444444' }, areaStyle: { color: '#333333' } },
  selectedDataBackground: { lineStyle: { color: '#777777' }, areaStyle: { color: '#555555' } },
  handleStyle: { color: '#555555', borderColor: '#888888' },
  moveHandleSize: 0,
  textStyle: { color: COLORS.muted },
};
