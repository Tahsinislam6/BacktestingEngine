<script>
  import { onMount } from 'svelte';
  import { getStrategies, getDatasets, getLayouts, getRuns, getRun, postRun, postSweep, postPortfolio } from './lib/api.js';
  import { isActive, needsPolling } from './lib/status.js';
  import RunForm from './components/RunForm.svelte';
  import History from './components/History.svelte';
  import RunView from './components/RunView.svelte';
  import SweepForm from './components/SweepForm.svelte';
  import SweepView from './components/SweepView.svelte';
  import PortfolioForm from './components/PortfolioForm.svelte';
  import PortfolioView from './components/PortfolioView.svelte';
  import ChartPage from './components/ChartPage.svelte';

  let strategies = $state([]);
  let costPct = $state('0');           // the trading cost, kept while you switch between the forms
  // The single run and the sweep trade one dataset, so they cannot use a strategy that trades several together.
  const singleStrategies = $derived(strategies.filter((s) => !s.multiAsset));
  let datasets = $state([]);
  let layouts = $state([]);
  let runs = $state([]);
  let selected = $state(null);
  let loadError = $state('');
  let ready = $state(false);
  let mode = $state('run');           // what is showing: the form of 'run', 'sweep' or 'portfolio', or the 'charts' page

  // The buttons of the side bar; `icon` is the path of a 24 x 24 line drawing.
  const MODES = [
    { id: 'run', label: 'Run', title: 'Single run', icon: 'M7 5l12 7-12 7z' },
    { id: 'sweep', label: 'Sweep', title: 'Density sweep', icon: 'M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4zM14 14h6v6h-6z' },
    { id: 'portfolio', label: 'Portfolio', title: 'Portfolio', icon: 'M12 3l9 5-9 5-9-5zM3 13l9 5 9-5' },
    { id: 'charts', label: 'Charts', title: 'Price charts', icon: 'M6 4v3M6 16v3M4 7h4v9H4zM14 3v3M14 14v5M12 6h4v8h-4zM20 8v2M20 16v3M18 10h4v6h-4z' },
  ];
  const KIND_NAMES = { sweep: 'Sweep', portfolio: 'Portfolio' };

  const ideasTotal = $derived(runs.reduce((sum, r) => sum + (r.ideas ?? 1), 0));

  async function refreshRuns() {
    runs = await getRuns();
  }

  async function select(id) {
    try {
      selected = await getRun(id);
    } catch (e) {
      loadError = e.message;
    }
  }

  // Called by the form; the form shows any error it throws.
  async function submit(request) {
    const id = await postRun(request);
    await refreshRuns();
    await select(id);
  }

  async function submitPortfolio(request) {
    const id = await postPortfolio(request);
    await refreshRuns();
    await select(id);
  }

  async function submitSweep(request) {
    const id = await postSweep(request);
    await refreshRuns();
    await select(id);
  }

  onMount(async () => {
    try {
      [strategies, datasets, layouts, runs] = await Promise.all([getStrategies(), getDatasets(), getLayouts(), getRuns()]);
      if (runs.length > 0) await select(runs[0].id);
    } catch (e) {
      loadError = e.message;
    }
    ready = true;
  });

  // While any run is queued or running, ask again for the history (and for the selected run, if it is the unfinished one).
  const polling = $derived(needsPolling(runs, selected));

  async function poll() {
    try {
      const id = isActive(selected?.status) ? selected.id : null;
      if (id) {
        const latest = await getRun(id);
        if (selected?.id === id) selected = latest;
      }
      await refreshRuns();
    } catch {
      // a missed poll is not worth showing; the next one tries again
    }
  }

  $effect(() => {
    if (!polling) return;
    const timer = setInterval(poll, 600);
    return () => clearInterval(timer);
  });
</script>

<div class="shell">
  <nav aria-label="What to run">
    <span class="logo" aria-hidden="true">
      <svg viewBox="0 0 24 24"><path d="M4 17l5-6 4 3 7-9" /></svg>
    </span>
    {#each MODES as m (m.id)}
      <button class:on={mode === m.id} aria-pressed={mode === m.id} title={m.title} onclick={() => (mode = m.id)}>
        <svg viewBox="0 0 24 24" aria-hidden="true"><path d={m.icon} /></svg>
        <span>{m.label}</span>
      </button>
    {/each}
  </nav>

  <div class="page">
    <header>
      <h1>
        <span class="muted">Backtest</span> <span class="muted">/</span>
        {mode === 'charts' ? 'Charts' : selected ? `${KIND_NAMES[selected.kind] ?? 'Run'} #${selected.id}` : 'New'}
      </h1>
      <span class="muted small">{runs.length} {runs.length === 1 ? 'run' : 'runs'} logged · {ideasTotal.toLocaleString('en-US')} ideas tried</span>
    </header>

    {#if loadError}
      <div class="error-box banner">{loadError}</div>
    {/if}

    {#if mode === 'charts'}
      <main class="wide"><ChartPage {datasets} {layouts} /></main>
    {:else}
    <main>
      <aside>
      {#if mode === 'run'}
        <RunForm strategies={singleStrategies} {datasets} {layouts} bind:costPct onsubmit={submit} />
      {:else if mode === 'sweep'}
        <SweepForm strategies={singleStrategies} {datasets} {layouts} bind:costPct onsubmit={submitSweep} />
      {:else}
        <PortfolioForm {strategies} {datasets} {layouts} bind:costPct onsubmit={submitPortfolio} />
      {/if}
      <History {runs} selectedId={selected?.id} onselect={select} />
    </aside>
    <section>
      {#if selected && selected.kind === 'sweep'}
        <SweepView run={selected} />
      {:else if selected && selected.kind === 'portfolio'}
        <PortfolioView run={selected} />
      {:else if selected}
        <RunView run={selected} />
      {:else if ready && !loadError}
        <div class="panel empty">
          <h3>No run selected</h3>
          <p class="muted">Pick a dataset and a strategy on the left and press <b>Run backtest</b>.</p>
        </div>
      {/if}
    </section>
    </main>
    {/if}
  </div>
</div>

<style>
  .shell { display: grid; grid-template-columns: 76px minmax(0, 1fr); min-height: 100vh; }

  nav {
    position: sticky; top: 0; height: 100vh; display: flex; flex-direction: column; align-items: center; gap: 8px;
    padding: 16px 8px; background: var(--panel); border-right: 1px solid var(--border);
  }
  nav svg { width: 18px; height: 18px; fill: none; stroke: currentColor; stroke-width: 1.7; stroke-linecap: round; stroke-linejoin: round; }
  .logo { display: grid; place-items: center; width: 36px; height: 36px; border-radius: 10px; background: var(--accent); color: #0a0a0a; margin-bottom: 18px; }
  .logo svg { stroke-width: 2.4; }
  nav button { display: flex; flex-direction: column; align-items: center; gap: 3px; width: 100%; padding: 8px 0 6px; background: transparent; border-color: transparent; color: var(--muted); font-size: 10px; }
  nav button:hover:not(:disabled) { color: var(--text); }
  nav button.on { background: var(--panel-2); border-color: var(--border); color: var(--text); }

  .page { width: 100%; max-width: 1440px; margin: 0 auto; padding: 0 24px 48px; min-width: 0; }
  header { display: flex; align-items: center; justify-content: space-between; gap: 14px; flex-wrap: wrap; padding: 18px 0 16px; }
  header h1 { font-size: 15px; }
  .banner { margin-bottom: 16px; }
  main { display: grid; grid-template-columns: 340px minmax(0, 1fr); gap: 16px; align-items: start; }
  main.wide { grid-template-columns: minmax(0, 1fr); }
  aside { display: flex; flex-direction: column; gap: 16px; }
  section { min-width: 0; }
  .empty { padding: 64px 24px; justify-content: center; text-align: center; }
  .empty h3 { justify-content: center; }
  .empty p { margin: 8px 0 0; }
  @media (max-width: 900px) {
    .shell { grid-template-columns: minmax(0, 1fr); }
    nav { position: static; height: auto; flex-direction: row; border-right: 0; border-bottom: 1px solid var(--border); padding: 10px 16px; }
    nav button { width: 76px; }
    .logo { margin: 0 12px 0 0; }
    .page { padding: 0 16px 32px; }
    main { grid-template-columns: minmax(0, 1fr); }
  }
</style>
