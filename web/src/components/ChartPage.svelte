<script>
  import { onMount } from 'svelte';
  import { createChart, CandlestickSeries, HistogramSeries, CrosshairMode } from 'lightweight-charts';
  import LayoutSelect from './LayoutSelect.svelte';
  import { getBars } from '../lib/api.js';
  import { toCandles, hasVolume } from '../lib/charts.js';
  import { COLORS } from '../lib/theme.js';

  let { datasets, layouts = [] } = $props();

  let dataset = $state('');
  let layout = $state('auto');
  let logScale = $state(false);
  let showVolume = $state(true);
  let loading = $state(false);
  let error = $state('');
  let bars = $state(null);          // what the server last sent: {timestamps, open, high, low, close, volume}

  let element;
  let chart;
  let candleSeries;
  let volumeSeries;

  const prepared = $derived(bars ? toCandles(bars) : { candles: [], volumes: [] });
  const canShowVolume = $derived(bars ? hasVolume(bars) : false);

  // Pick the first dataset as soon as the list arrives.
  $effect(() => {
    if (!dataset && datasets.length > 0) dataset = datasets[0];
  });

  // Load the bars whenever the dataset or the layout changes. An answer that arrives after another choice was made is dropped.
  let latest = 0;
  $effect(() => {
    if (!dataset) return;
    const mine = ++latest;
    loading = true;
    error = '';
    getBars(dataset, layout)
      .then((data) => {
        if (mine === latest) bars = data;
      })
      .catch((e) => {
        if (mine === latest) {
          bars = null;
          error = e.message;
        }
      })
      .finally(() => {
        if (mine === latest) loading = false;
      });
  });

  onMount(() => {
    chart = createChart(element, {
      autoSize: true,
      layout: { background: { color: COLORS.panel }, textColor: COLORS.muted, attributionLogo: true },
      grid: { vertLines: { color: COLORS.grid }, horzLines: { color: COLORS.grid } },
      crosshair: { mode: CrosshairMode.Normal },
      rightPriceScale: { borderColor: COLORS.border, scaleMargins: { top: 0.05, bottom: 0.22 } },
      // the default minimum of 0.5 px a bar would cut a long history short
      timeScale: { borderColor: COLORS.border, minBarSpacing: 0.02 },
    });
    candleSeries = chart.addSeries(CandlestickSeries, {
      upColor: '#199e70', downColor: COLORS.bad, borderVisible: false, wickUpColor: '#199e70', wickDownColor: COLORS.bad,
    });
    // The volume sits at the bottom fifth of the chart, on its own scale.
    volumeSeries = chart.addSeries(HistogramSeries, { priceFormat: { type: 'volume' }, priceScaleId: 'volume' });
    chart.priceScale('volume').applyOptions({ scaleMargins: { top: 0.82, bottom: 0 } });
    return () => chart.remove();
  });

  // Draw whatever changed. A log scale needs prices above zero.
  const canLog = $derived(prepared.candles.length > 0 && prepared.candles.every((c) => c.low > 0));
  $effect(() => {
    if (!chart) return;
    candleSeries.setData(prepared.candles);
    volumeSeries.setData(prepared.volumes);
    chart.timeScale().fitContent();
    // The chart may not have its final width yet when the data arrives, so fit again once it has.
    requestAnimationFrame(() => chart?.timeScale().fitContent());
  });
  $effect(() => {
    if (!chart) return;
    chart.priceScale('right').applyOptions({ mode: logScale && canLog ? 1 : 0 });
  });
  $effect(() => {
    if (!chart) return;
    volumeSeries.applyOptions({ visible: showVolume && canShowVolume });
  });
</script>

<div class="panel">
  <div class="controls">
    <div>
      <label for="chart-dataset">Dataset</label>
      <select id="chart-dataset" bind:value={dataset}>
        {#each datasets as d (d)}<option value={d}>{d}</option>{/each}
      </select>
    </div>
    <div>
      <label for="chart-layout">Layout</label>
      <LayoutSelect id="chart-layout" {layouts} bind:value={layout} showHint={false} />
    </div>
    <label class="toggle" class:disabled={!canLog} title={canLog ? '' : 'The prices are not above zero everywhere'}>
      <input type="checkbox" bind:checked={logScale} disabled={!canLog} /> Log scale
    </label>
    <label class="toggle" class:disabled={!canShowVolume} title={canShowVolume ? '' : 'This file has no volume'}>
      <input type="checkbox" bind:checked={showVolume} disabled={!canShowVolume} /> Volume
    </label>
    <span class="muted small count">
      {#if loading}Loading…{:else if bars}{prepared.candles.length.toLocaleString('en-US')} bars{/if}
    </span>
  </div>

  {#if error}<div class="error-box">{error}</div>{/if}
  {#if !error && datasets.length === 0}<p class="muted">There are no datasets in the data folder.</p>{/if}
  <div class="chart" bind:this={element}></div>
</div>

<style>
  .controls { display: flex; gap: 16px; align-items: flex-end; flex-wrap: wrap; margin-bottom: 12px; }
  .controls select { min-width: 200px; }
  .toggle { display: flex; align-items: center; gap: 6px; margin: 0 0 8px; cursor: pointer; user-select: none; }
  .toggle input { width: auto; }
  .toggle.disabled { opacity: 0.5; cursor: not-allowed; }
  .count { margin: 0 0 8px auto; }
  .chart { width: 100%; height: 600px; }
</style>
