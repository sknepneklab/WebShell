// Shells for the tests, made from scenes in the same way as on the page.

import createWebShell from '../docs/engine/webshell.mjs';
import { apply, check, make } from '../docs/js/build.js';
import { FORMAT, VERSION, readScene } from '../docs/js/scene.js';

const { Shell } = await createWebShell();
export { apply, check };

/** A scene from a few settings: { 'material.gamma': 100, ... } on top of another scene */
export function sceneOf(set = {}, base = {}) {
  const scene = readScene({ format: FORMAT, version: VERSION, ...base });
  for (const [path, value] of Object.entries(set)) {
    const [group, key] = path.split('.');
    scene[group][key] = value;
  }
  return readScene(scene);
}

export function shellOf(scene) {
  const shell = new Shell();
  make(shell, scene);
  return shell;
}

/** Run until the shell is at rest or this many steps are done. Returns its status. */
export function relax(shell, most = 20000) {
  for (let done = 0; done < most && !shell.finished(); done += 50) if (shell.run(50) < 50) break;
  return shell.status();
}

/** The worker of the page, without a page. send() answers like the page's engine client. Every frame counts as drawn. */
export async function startWorker() {
  const pending = new Map();
  let next = 1, frame = null, triangles = null, ready;
  const started = new Promise((resolve) => { ready = resolve; });
  globalThis.postMessage = (data) => {
    if (data.type === 'ready') ready();
    else if (data.type === 'frame') {
      triangles = data.triangles ?? triangles;
      frame = { ...data, triangles };
      setImmediate(() => onmessage({ data: { type: 'drawn' } }));
    } else {
      const { resolve, reject } = pending.get(data.id);
      pending.delete(data.id);
      if (data.error) reject(new Error(data.error));
      else resolve(data.value);
    }
  };
  globalThis.onmessage = null;
  await import('../docs/js/worker.js');
  await started;
  const send = (type, payload) => new Promise((resolve, reject) => {
    pending.set(next, { resolve, reject });
    onmessage({ data: { type, id: next++, payload: structuredClone(payload) } });
  });
  const until = async (condition, seconds = 40) => {
    for (const start = performance.now(); !condition(frame); await new Promise((r) => { setTimeout(r, 1); })) if (performance.now() - start > 1000 * seconds) throw new Error('this took too long');
    return frame;
  };
  return { send, until, get frame() { return frame; } };
}

let failed = 0, passed = 0;
export function ok(condition, what) {
  if (condition) passed++;
  else {
    failed++;
    console.log(`  FAILED ${what}`);
  }
}
export const near = (a, b, within, what) => ok(Math.abs(a - b) <= within, `${what}: ${a} instead of ${b}`);

/** groups: { name: function }. Runs those named on the command line, or all. */
export async function runGroups(groups) {
  const wanted = process.argv.slice(2);
  for (const [name, run] of Object.entries(groups)) {
    if (wanted.length && !wanted.includes(name)) continue;
    const before = failed;
    try { await run(); } catch (error) { ok(false, `${name}: ${error.message || error}`); }
    console.log(`${failed === before ? 'ok     ' : 'FAILED '} ${name}`);
  }
  console.log(`${passed} checks passed, ${failed} failed`);
  process.exitCode = failed ? 1 : 0;
}
