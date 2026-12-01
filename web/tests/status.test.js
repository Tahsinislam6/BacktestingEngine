import { describe, it, expect } from 'vitest';
import { isActive, isFinished, needsPolling } from '../src/lib/status.js';

describe('status', () => {
  it('queued and running are active, nothing else is', () => {
    expect(isActive('queued')).toBe(true);
    expect(isActive('running')).toBe(true);
    for (const s of ['done', 'failed', 'cancelled', '', undefined]) expect(isActive(s)).toBe(false);
  });
  it('done, failed and cancelled are finished, nothing else is', () => {
    for (const s of ['done', 'failed', 'cancelled']) expect(isFinished(s)).toBe(true);
    for (const s of ['queued', 'running', '', undefined]) expect(isFinished(s)).toBe(false);
  });
});

describe('needsPolling', () => {
  const run = (status) => ({ status });

  it('is false when nothing is queued or running', () => {
    expect(needsPolling([], null)).toBe(false);
    expect(needsPolling([run('done'), run('failed'), run('cancelled')], run('done'))).toBe(false);
  });
  it('keeps asking while the history shows an active run, even if the selected one is finished', () => {
    // the run finished between fetching the history and fetching the run itself
    expect(needsPolling([run('running')], run('done'))).toBe(true);
  });
  it('keeps asking about an active run that is not the selected one', () => {
    expect(needsPolling([run('done'), run('queued')], run('done'))).toBe(true);
    expect(needsPolling([run('running')], null)).toBe(true);
  });
  it('keeps asking while the selected run is active, even if the history already says it is finished', () => {
    expect(needsPolling([run('done')], run('running'))).toBe(true);
  });
});
