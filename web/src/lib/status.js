// The states of a run, as the server reports them.

// Still waiting or running: keep asking the server about it.
export const isActive = (status) => status === 'queued' || status === 'running';

// Over, one way or another.
export const isFinished = (status) => status === 'done' || status === 'failed' || status === 'cancelled';

// Whether the page should keep asking the server: something in the history, or the run on screen, is not finished yet.
// Both are checked because they are fetched at different moments and can disagree.
export const needsPolling = (runs, selected) => runs.some((r) => isActive(r.status)) || isActive(selected?.status);
