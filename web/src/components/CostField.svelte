<script>
  import { costError } from '../lib/params.js';

  // The one trading cost, shared by the run, sweep and portfolio forms.
  let { id, value = $bindable('0') } = $props();

  const error = $derived(costError(value));
</script>

<div class="cost">
  <div class="line">
    <label for={id}>Cost per trade (%)</label>
    <input {id} class="mono" inputmode="decimal" bind:value aria-invalid={error ? 'true' : 'false'} />
  </div>
  {#if error}
    <p class="hint bad">{error}</p>
  {:else}
    <p class="hint">Commission, slippage and spread in one. Charged on every buy and every sell; 0.1 means 0.1%.</p>
  {/if}
</div>

<style>
  .cost { display: flex; flex-direction: column; }
</style>
