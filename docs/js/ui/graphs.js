// The graphs of the page and the record of values behind them.

import { closed, shapeMeasure } from '../scene.js';
import { QUANTITIES, kindOf, unpack } from '../view/colour.js';
import { h } from './dom.js';
import { BarGraph, LineGraph } from './graph.js';

const MOST = 1200;                 // samples kept; beyond that every second one is dropped

/** Values against the number of steps, thinned out as a run gets long. */
export class History {
  constructor() { this.clear(); }

  clear() {
    this.every = 1;
    this.count = 0;
    this.rows = [];
  }

  add(row) {
    const last = this.rows.at(-1);
    if (last && row.step < last.step) this.clear();       // it starts again
    else if (last && row.step === last.step) {            // paused, or something changed at the same instant
      this.rows[this.rows.length - 1] = row;
      return;
    }
    if (this.count++ % this.every) return;
    this.rows.push(row);
    if (this.rows.length < MOST) return;
    this.rows = this.rows.filter((_, i) => i % 2 === 0);
    this.every *= 2;
  }

  column(name) { return { x: this.rows.map((row) => row.step), y: this.rows.map((row) => row[name]) }; }
}

/** The names of the lines, for a graph that has several. */
export const graphKey = (spec) => spec.key && h('div', { class: 'graph__key' }, ...spec.key.map((name) => h('span', {}, h('i'), name)));
export const graphName = (spec, scene) => (typeof spec.label === 'function' ? spec.label(scene) : spec.label);

const axes = (yName, more = {}) => ({ xLabel: 'steps', xName: 'steps', yLabel: yName, yName, ...more });
const against = (yName, more = {}) => ({ xLabel: 'Föppl–von Kármán number γ', xName: '= γ', yLabel: yName, yName, wait: 'Start a sweep on the Method tab', ...more });
const three = (read) => [['bending', 'bending', 2], ['stretching', 'stretching', 1], ['energy', 'total', 0]].map(([column, label, tone]) => ({ ...read(column), label, tone, dashed: tone === 2 }));

/** Sweeps cover one decade or many, so the kind of axis depends on them. */
const wide = (sweeps) => {
  const all = sweeps.flatMap((s) => s.rows.map((row) => row.gamma));
  return !all.length || Math.max(...all) / Math.min(...all) >= 8;
};

// needs: a condition on the scene without which the graph says nothing
export const GRAPHS = {
  energy: {
    label: 'Energy', key: ['total', 'stretching', 'bending'],
    make: () => new LineGraph('Energy against steps', axes('energy (κ)')),
    fill: (graph, app) => {
      // The first steps can be so high that nothing else could be seen.
      const { y } = app.history.column('energy'), sorted = [...y].sort((a, b) => a - b), high = sorted[Math.floor(0.9 * (sorted.length - 1))], low = sorted[0];
      const cut = (e) => (y.length > 20 && e > high + 2 * (high - low) ? NaN : e);
      graph.set(three((name) => { const c = app.history.column(name);  return { x: c.x, y: c.y.map((v, i) => (Number.isNaN(cut(y[i])) ? NaN : v)) }; }));
    },
  },
  shape: {
    label: (scene) => shapeMeasure(scene).label,
    make: (scene) => new LineGraph(`${shapeMeasure(scene).label} against steps`, axes(shapeMeasure(scene).name)),
    fill: (graph, app) => {
      const { key, log } = shapeMeasure(app.scene);
      graph.set([app.history.column(key)], { logY: log });
    },
  },
  sweep: {
    label: (scene) => `${shapeMeasure(scene).label} in a sweep`,
    make: (scene) => new LineGraph(`${shapeMeasure(scene).label} against the Föppl–von Kármán number`, against(shapeMeasure(scene).name)),
    fill: (graph, app) => {
      const { key, log } = shapeMeasure(app.scene), last = app.sweeps.length - 1;
      graph.set(app.sweeps.map((s, i) => {
        const rows = [...s.rows].sort((a, b) => a.gamma - b.gamma);
        return { x: rows.map((row) => row.gamma), y: rows.map((row) => row[key]), past: i < last, points: true, name: last > 0 ? s.name : '' };
      }), { logX: wide(app.sweeps), logY: log, marks: app.thresholds });
    },
  },
  curve: {
    label: 'Energy in a sweep', key: ['total', 'stretching', 'bending'],
    make: () => new LineGraph('Energy against the Föppl–von Kármán number', against('energy (κ)')),
    fill: (graph, app) => {
      const rows = [...(app.sweeps.at(-1)?.rows ?? [])].sort((a, b) => a.gamma - b.gamma);
      graph.set(three((name) => ({ x: rows.map((row) => row.gamma), y: rows.map((row) => row[name]), points: true })), { logX: wide(app.sweeps), marks: app.thresholds });
    },
  },
  path: {
    label: (scene) => `${shapeMeasure(scene).label} while it grows`, needs: (scene) => scene.growth.grow,
    make: (scene) => new LineGraph(`${shapeMeasure(scene).label} against the present Föppl–von Kármán number`, against(shapeMeasure(scene).name, { wait: 'Press Run to let it grow' })),
    fill: (graph, app) => {
      const { key, log } = shapeMeasure(app.scene), { rows } = app.history;
      graph.set([{ x: rows.map((row) => row.gamma), y: rows.map((row) => row[key]) }], { logX: true, logY: log, marks: closed(app.scene) ? app.thresholds : [] });
    },
  },
  vertices: {
    label: 'Number of vertices', needs: (scene) => scene.remeshing.remesh,
    make: () => new LineGraph('Number of vertices against steps', axes('vertices', { least: 10 })),
    fill: (graph, app) => graph.set([app.history.column('vertices')]),
  },
  force: {
    label: 'Force that is left', needs: (scene) => scene.method.name === 'fire',
    make: () => new LineGraph('Largest force against steps', axes('largest move', { logY: true })),
    fill: (graph, app) => {
      const value = app.scene.method.tolerance;
      graph.set([app.history.column('residual')], { reference: { value, name: 'at rest' } });
    },
  },
};
export const graphsFor = (scene) => Object.entries(GRAPHS).filter(([, spec]) => !spec.needs || spec.needs(scene));

/** How the quantity that is shown by colour is distributed. */
export function histogram(app) {
  const graph = new BarGraph('Distribution over vertices', {});
  graph.fill = () => {
    const { viewer, scene: { view } } = app, name = view.colour, quantity = QUANTITIES[name], { scale } = viewer;
    if (!quantity || !app.frame || viewer.stale) return graph.set([]);
    const kinds = !!quantity.kinds, all = kinds ? Array.from({ length: viewer.N }, (_, i) => (viewer.rim[i] ? NaN : viewer.degree(i))) : app.frame.values[name];
    const values = Array.from(all ?? []).filter(Number.isFinite);
    if (!values.length || (!kinds && !scale.table)) return graph.set([]);
    let low = values.reduce((a, b) => Math.min(a, b)), high = values.reduce((a, b) => Math.max(a, b)), n = 24;
    if (kinds) {
      [low, high] = [low - 0.5, high + 0.5];
      n = high - low;
    } else if (high - low < 1e-6 * Math.max(1e-6, Math.abs(high))) [low, high] = [low - Math.max(1e-6, 0.01 * Math.abs(low)), high + Math.max(1e-6, 0.01 * Math.abs(high))];
    const bars = Array.from({ length: n }, (_, i) => {
      const from = low + (i * (high - low)) / n, to = low + ((i + 1) * (high - low)) / n;
      return { from, to, count: 0, colour: unpack(kinds ? viewer.theme.balls[kindOf((from + to) / 2)] : scale.colour((from + to) / 2)) };
    });
    for (const v of values) bars[Math.max(0, Math.min(n - 1, Math.floor(((v - low) / (high - low)) * n)))].count++;
    graph.set(bars, { xLabel: quantity.label.toLowerCase(), discrete: kinds });
  };
  return graph;
}
