// Owns the engine. The page sends commands and gets frames back.
//
// After each frame the worker waits until the page has drawn it, so the two can never drift apart and frames do not
// pile up.

import createWebShell from '../engine/webshell.mjs';
import { apply, check, make } from './build.js';
import { kindOfShell } from './scene.js';

const LONGEST_FRAME = 40;          // ms spent stepping before a frame is sent, whatever the speed says
const UNDO = 30;                   // changes by hand that can be taken back
const PATIENCE = 20000;            // steps for one point of a sweep
const CHOSEN = ['neighbours', 'curvature', 'gauss', 'strain', 'bending', 'stretching', 'growth'];

const { Shell } = await createWebShell();
let engine = null;
let scene = null;
let running = false;
let waiting = false;               // a frame is on its way to the page
let scheduled = false;
let shown = { values: [], chosen: -1 };
let msPerStep = 0.2;
let systemNumber = 0;
let meshNumber = 0;                // grows whenever the triangles have changed
let meshKey = '';
let collapses = 0;
let renumbered = false;            // vertices may have other numbers than before
let sentMesh = -1;
let undo = 0;
let sweep = null;                  // { gammas, rows, steps }: relaxes the shell at one gamma after the other

function sendFrame(extra = {}) {
  if (!engine) return;
  const status = engine.status(), frame = { type: 'frame', system: systemNumber, running, status, undo, values: {}, ...extra };
  const key = [systemNumber, status.vertices, status.splits, status.collapses, status.flips].join();
  if (status.collapses !== collapses) renumbered = true;
  collapses = status.collapses;
  if (renumbered) frame.renumbered = true;
  renumbered = false;
  if (key !== meshKey) {
    meshKey = key;
    meshNumber++;
  }
  frame.mesh = meshNumber;
  if (sentMesh !== meshNumber) {
    sentMesh = meshNumber;
    frame.triangles = engine.triangles();
  }
  frame.positions = engine.positions();
  for (const name of shown.values) frame.values[name] = engine.values(name);
  if (shown.chosen >= 0 && shown.chosen < status.vertices) {
    frame.chosen = { id: shown.chosen };
    for (const name of CHOSEN) frame.chosen[name] = engine.values(name)[shown.chosen];
  }
  if (sweep) frame.sweep = { rows: sweep.rows, of: sweep.gammas.length };
  waiting = true;
  postMessage(frame, [frame.positions, frame.triangles, ...Object.values(frame.values)].filter(Boolean).map((a) => a.buffer));
}

// ------------------------------------------------------------------------------------------------------------- sweeps

/** A shell at rest may be on top of a hill for a new material. A small push shows whether it is. Noise alone is not
    enough for a flat sheet: hardly any of it has the slow, long wave of buckling, and the rest is gone before that has grown. */
function push(amount, seed) {
  const flat = kindOfShell(scene) !== 'sphere' && engine.status().height < 0.02;
  if (flat) check(engine.bend(0.02));
  if (flat || engine.finished()) check(engine.shake(amount, seed));
}

/** Go to the next gamma of the sweep. */
function nextPoint() {
  scene.material.gamma = sweep.gammas[sweep.rows.length];
  apply(engine, scene);
  push(0.01, 1 + sweep.rows.length);
  sweep.steps = 0;
}

/** Returns true when the whole sweep is done. */
function sweepOn(done) {
  sweep.steps += done;
  if (!engine.finished() && sweep.steps < PATIENCE) return false;
  const s = engine.status();
  sweep.rows.push({ gamma: scene.material.gamma, energy: s.energy, stretching: s.stretching, bending: s.bending, roughness: s.roughness, height: s.height, volume: s.volume, rest: engine.finished() });
  if (sweep.rows.length === sweep.gammas.length) return true;
  nextPoint();
  return false;
}

function stopSweep() {
  const was = sweep;
  sweep = null;
  return was;
}

// ------------------------------------------------------------------------------------------------------------ running

function tick() {
  scheduled = false;
  if (!running || waiting) return;
  const begin = performance.now();
  let total = 0, wanted = scene.method.speed, stopped = '';
  if (sweep) wanted = Infinity;                                                 // the picture is only for company
  do {
    const n = Math.max(1, Math.min(wanted - total, Math.floor(LONGEST_FRAME / msPerStep), 200)), before = performance.now(), done = engine.run(n);
    if (done > 0) msPerStep = 0.8 * msPerStep + (0.2 * (performance.now() - before)) / done;
    total += done;
    if (sweep) {
      if (done < n && !engine.finished()) stopped = engine.message();
      else if (sweepOn(done)) {
        const { rows, gammas } = sweep, finished = { rows, of: gammas.length };
        sweep = null;
        running = false;
        return sendFrame({ sweep: finished, finished: true, swept: true });
      }
    } else if (engine.finished()) {
      running = false;
      return sendFrame({ finished: true });
    } else if (done < n) stopped = engine.message() || 'The shell could not go on.';
  } while (!stopped && total < wanted && performance.now() - begin < LONGEST_FRAME - msPerStep);
  if (stopped) {
    running = false;
    stopSweep();
    sendFrame({ stopped });
  } else sendFrame();
}

function schedule() {
  if (scheduled || !running || waiting) return;
  scheduled = true;
  setTimeout(tick, 0);
}

/** Changes that the user makes to the shell. They can be taken back, and a run goes on. */
const edits = {
  split({ edge }) { check(engine.split(...edge)); },
  collapse({ edge }) { check(engine.collapse(...edge)); },
  flip({ edge }) { check(engine.flip(...edge)); },
  refine() { check(engine.refine()); },
  remesh() { check(engine.remesh()); },
  splitLong() { check(engine.split_long(scene.remeshing.longest * scene.remeshing.edge)); },
  collapseShort() { check(engine.collapse_short(scene.remeshing.shortest * scene.remeshing.edge)); },
  equalise() { check(engine.equalise()); },
  shake({ amount, seed }) { check(engine.shake(amount, seed)); },
  stretch({ factor }) { check(engine.stretch(factor)); },
  bend({ amount }) { check(engine.bend(amount)); },
  swell({ vertex, width, amount }) { check(engine.swell(vertex, width, amount)); },
  pull({ vertex, to, width }) { check(engine.pull(vertex, ...to, width)); },
};

const commands = {
  create({ scene: next }) {
    // Try it with a new engine; if it fails, the shell on screen stays.
    const e = new Shell();
    try {
      make(e, next);
    } catch (error) {
      e.delete();
      throw error;
    }
    engine?.delete();
    engine = e;
    scene = next;
    systemNumber++;
    running = false;
    undo = 0;
    stopSweep();
    msPerStep = 0.2;
  },
  settings({ scene: next }) {
    const { gamma } = scene.material, other = ['gamma', 'stretching', 'bending', 'poisson', 'curvature'].some((key) => next.material[key] !== scene.material[key]);
    if (other && !sweep) push(0.005, 1 + (engine.status().steps % 1000000));
    apply(engine, sweep ? { ...next, material: { ...next.material, gamma } } : next);      // during a sweep gamma belongs to the sweep
    scene = sweep ? { ...next, material: { ...next.material, gamma } } : next;
  },
  show(what) { shown = { ...shown, ...what }; },
  run() {
    if (engine.finished()) engine.again();
    running = true;
  },
  pause() { running = false; },
  step({ steps }) {
    running = false;
    if (engine.finished()) return;
    if (engine.run(steps) < steps && !engine.finished()) throw new Error(engine.message() || 'The shell could not go on.');
  },
  sweep({ gammas }) {
    sweep = { gammas, rows: [], steps: 0 };
    nextPoint();
    running = true;
  },
  /** part: this change belongs to the one before, as when a vertex is dragged */
  edit({ what, part = false, ...details }) {
    if (!part) engine.remember();
    try { edits[what](details); } catch (error) {
      if (!part) check(engine.go_back());
      throw error;
    }
    if (part) return;
    if (++undo > UNDO) {
      engine.forget_first();
      undo = UNDO;
    }
  },
  release() { engine.release(); },
  undo() {
    if (!undo) return;
    engine.release();
    check(engine.go_back());
    undo--;
    meshKey = '';
    renumbered = true;
  },
  /** The shell as it is now, ready for JSON */
  surface() {
    const s = engine.surface();
    return Object.fromEntries(Object.entries(s).map(([key, value]) => [key, ArrayBuffer.isView(value) ? Array.from(value) : value]));
  },
  /** Everything about all vertices, for a file */
  table() {
    const { places } = engine.surface(), N = engine.size(), table = { id: Array.from({ length: N }, (_, i) => i) };
    'xyz'.split('').forEach((axis, k) => { table[axis] = Array.from({ length: N }, (_, i) => places[3 * i + k]); });
    for (const name of ['neighbours', 'curvature', 'gauss', 'strain', 'shear', 'tension', 'stretching', 'bending', 'growth', 'force']) table[name] = [...engine.values(name)];
    return table;
  },
};
const QUIET = ['surface', 'table'];                                             // these change nothing, so no frame is needed

onmessage = ({ data }) => {
  if (data.type === 'drawn') {
    waiting = false;
    schedule();
    return;
  }
  const reply = { type: 'reply', id: data.id };
  try {
    reply.value = commands[data.type](data.payload ?? {});
  } catch (error) {
    reply.error = error.message || String(error);
  }
  if (!QUIET.includes(data.type)) sendFrame();                                  // first, so the page has seen the result when the command is done
  postMessage(reply);
  schedule();
};

postMessage({ type: 'ready' });
