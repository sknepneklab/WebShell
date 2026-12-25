// The state of the page and everything that can be done to it.
//
// The scene holds all settings, and the worker holds the shell. A change of a setting goes through change(), which
// updates the scene and tells whoever needs to know. Changes of the shell by hand go through edit(). Parts of the page
// listen with on().

import { EXAMPLES } from '../examples/index.js';
import { EngineClient } from './engine-client.js';
import { meshFile, objFile, script } from './export.js';
import { BENDING, FORMAT, STRETCHING, VERSION, clone, closed, defaultScene, kindOfShell, readScene, shapeMeasure, thresholds } from './scene.js';
import { $, download, format, h } from './ui/dom.js';
import { History } from './ui/graphs.js';
import { icon } from './ui/icons.js';
import { drawLegends } from './ui/legend.js';
import { Viewer } from './view/viewer.js';

const OLD_SWEEPS = 4;                       // that stay in the graph for comparison
const REBUILDS = ['material', 'method', 'growth', 'remeshing'];

export class App {
  constructor() {
    this.listeners = new Map();
    this.scene = defaultScene();
    this.frame = null;
    this.running = false;
    this.rested = false;                    // the last run ended because the shell was at rest
    this.history = new History();
    this.sweeps = [];                       // [{ name, what, rows, of }], the latest one last
    this.chosen = -1;                       // number of the vertex that is selected
    this.live = new Set();                  // functions that refresh numbers in the panels
    this.shownGraphs = new Set();
    this.tool = {};                         // the tool in use; see js/tools/index.js
    this.viewer = new Viewer($('stage'), this);
    this.engine = new EngineClient({
      onFrame: (frame) => this.#receive(frame),
      onCrash: (message) => this.notice(message, true),
    });
    this.on('drawn', () => {
      this.engine.drawn();
      this.#refresh();
    });
  }

  on(event, listener) {
    if (!this.listeners.has(event)) this.listeners.set(event, []);
    this.listeners.get(event).push(listener);
  }

  emit(event, detail) {
    for (const listener of this.listeners.get(event) ?? []) listener(detail);
  }

  // ----------------------------------------------------------------- frames

  #receive(frame) {
    const fresh = frame.system !== this.frame?.system, s = frame.status;
    this.frame = frame;
    if (fresh) this.history.clear();
    if ((fresh || frame.renumbered) && this.chosen >= 0) this.select(-1);
    this.history.add({
      step: s.steps, energy: s.energy, stretching: s.stretching, bending: s.bending, residual: s.residual, roughness: s.roughness, height: s.height,
      volume: s.volume, gamma: s.gamma, vertices: s.vertices, quality: s.quality,
    });
    if (frame.sweep && this.sweeps.length) this.sweeps.at(-1).rows = frame.sweep.rows;
    this.viewer.show(frame);
    if (fresh) this.emit('system');
    if (frame.stopped) {
      this.setRunning(false);
      this.notice(frame.stopped, true);
    }
    if (frame.finished) {
      this.rested = true;
      this.setRunning(false);
      if (frame.swept) this.#swept();
      else this.notice(this.#result(s));
    }
    this.emit('frame', frame);
  }

  #result(s) {
    const { key, name } = shapeMeasure(this.scene);
    return `${s.message} Its energy is ${format(s.energy, 4)} κ and its ${name} ${format(s[key])}.`;
  }

  /** Numbers and graphs are for reading, so a few times per second is enough. */
  #refresh(now = performance.now()) {
    if (this.running && now - (this.refreshed ?? 0) < 160) return;
    this.refreshed = now;
    for (const refresh of this.live) if (!refresh()) this.live.delete(refresh);
    for (const graph of this.shownGraphs) {
      if (graph.element.isConnected) {
        graph.used = true;
        graph.refresh();
      } else if (graph.used) this.shownGraphs.delete(graph);
    }
    this.emit('refresh');
  }

  // ---------------------------------------------------------------- running

  setRunning(running) {
    this.running = running;
    this.emit('running');
  }

  async run() {
    if (this.running) return;
    this.notice(null);
    this.rested = false;
    this.setRunning(true);
    await this.engine.send('run');
  }

  async pause() {
    if (!this.running) return;
    this.rested = false;
    this.setRunning(false);
    await this.engine.send('pause');
  }

  toggle() { return this.running ? this.pause() : this.run(); }

  /** A shell that has come to rest moves on when something has changed. One that was paused does not. */
  wake() { return this.rested ? this.run() : undefined; }

  async step() {
    this.rested = false;
    this.setRunning(false);
    await this.try(() => this.engine.send('step', { steps: this.scene.method.speed }));
  }

  /** Do something that can be refused, and show the reason if it is. Returns true on success. */
  async try(action) {
    try {
      this.notice(null);
      await action();
      return true;
    } catch (error) {
      this.notice(error.message, true);
      return false;
    }
  }

  // --------------------------------------------------------------- settings

  /** Change one setting. The panel is drawn again if other controls depend on it. */
  change(group, key, value) {
    if (this.scene[group][key] === value) return;
    this.scene[group][key] = value;
    if (group === 'view') {
      this.show();
      if (key === 'perspective') this.viewer.camera.perspective = value;
      if (key === 'colour') this.sidebar.renderPanel();
      if (key === 'graph') this.emit('graph');
      return;
    }
    if (group === 'system') this.reset();
    else if (REBUILDS.includes(group)) {
      this.#sendSettings();
      if (key !== 'speed') this.wake();
    }
    if (typeof value !== 'number' || ['m', 'n', 'sectors'].includes(key)) this.sidebar.renderPanel();
  }

  /** Sliders can fire faster than the worker answers, so only the latest settings are sent. */
  async #sendSettings() {
    this.unsent = true;
    if (this.sending) return;
    this.sending = true;
    while (this.unsent) {
      this.unsent = false;
      await this.try(() => this.engine.send('settings', { scene: this.#settings() }));
    }
    this.sending = false;
  }

  /** The scene without the saved shell, which can be large */
  #settings() { return clone({ ...this.scene, saved: null }); }

  /** Tell the worker which values the picture needs. */
  async show() {
    const { colour } = this.scene.view;
    this.viewer.recolour();
    await this.engine.send('show', { values: ['plain', 'neighbours'].includes(colour) ? [] : [colour], chosen: this.chosen });
  }

  hold(held) {
    this.viewer.scale.held = held;
    this.viewer.recolour();
  }

  // ------------------------------------------------------------------ shell

  /** Make the shell described by the scene. If that is refused, the old settings come back. */
  async build() {
    this.rested = false;
    this.setRunning(false);
    try {
      await this.engine.send('create', { scene: clone(this.scene) });
      this.good = clone(this.scene);
      this.notice(null);
      return true;
    } catch (error) {
      if (this.good) this.scene = { ...clone(this.good), view: this.scene.view };
      this.notice(error.message, true);
      this.sidebar.renderPanel();
      return false;
    }
  }

  /** Start again from the same shape, running if it was running. */
  async reset() {
    const { running } = this;
    if (!(await this.build())) return;
    if (running) await this.run();
  }

  async openExample(id) {
    const example = EXAMPLES.find((e) => e.id === id) ?? EXAMPLES[0];
    await this.loadScene({ format: FORMAT, version: VERSION, ...example.scene, id: example.id, label: example.label }, example.look);
    const url = new URL(location.href);
    if (example.id === EXAMPLES[0].id) url.searchParams.delete('example');
    else url.searchParams.set('example', example.id);
    history.replaceState(null, '', url);
  }

  async loadScene(source, look = 'slanted') {
    this.scene = readScene(source);
    this.good = null;
    this.sweeps = [];
    this.viewer.camera.following = true;
    this.viewer.camera.perspective = this.scene.view.perspective;
    this.viewer.scale.held = false;
    this.emit('scene');
    await this.show();
    await this.build();
    this.viewer.lookFrom(look);
    this.useTool(this.tools[0]);
    this.sidebar.renderPanel();
  }

  /** One of the buttons in the guide. set changes settings, fresh makes the shell anew, run does anything else, look turns the picture. */
  async attempt({ set = {}, fresh = false, run, look, start = true, sweep = false }) {
    await this.try(async () => {
      const groups = new Set(Object.keys(set).map((path) => path.split('.')[0])), scene = clone(this.scene);
      for (const [path, value] of Object.entries(set)) {
        const [group, key] = path.split('.');
        scene[group][key] = value;
      }
      this.scene = readScene(scene);
      if (groups.has('view')) {
        await this.show();
        this.emit('graph');
      }
      if (groups.has('system') || fresh) {
        if (!(await this.build())) return;
      } else if (REBUILDS.some((group) => groups.has(group))) await this.#sendSettings();
      if (look) this.viewer.lookFrom(look);
      await run?.(this);
      if (sweep) await this.sweep();
      else if (start) await this.run();
    });
    this.sidebar.renderPanel();
  }

  // ----------------------------------------------------------------- sweeps

  /** Let the shell come to rest at one Föppl–von Kármán number after the other, and record its shape. */
  async sweep() {
    const { from, to, points } = this.scene.sweep, even = Math.max(from, to) / Math.min(from, to) < 8;
    const gammas = Array.from({ length: points }, (_, i) => {
      const f = i / (points - 1);
      return Number((even ? from + f * (to - from) : from * (to / from) ** f).toPrecision(6));
    });
    const { system, material } = this.scene, { noise, seed, bend, ...shape } = system, what = JSON.stringify(shape);
    const name = `${{ springs: 'springs', cauchy_green: 'Cauchy–Green', neo_hookean: 'neo-Hookean' }[material.stretching]} + ${{ normals: 'normals', area_gradient: 'area gradient', laplacian: 'Laplacian', none: 'no bending' }[material.bending]}`;
    this.sweeps = [...this.sweeps.filter((s) => s.rows.length > 1 && s.what === what), { name, what, rows: [], of: points }].slice(-1 - OLD_SWEEPS);
    if (this.scene.view.graph !== 'curve') this.change('view', 'graph', 'sweep');
    this.notice(null);
    this.rested = false;
    this.setRunning(true);
    const started = await this.try(() => this.engine.send('sweep', { gammas }));
    if (!started) {
      this.sweeps.pop();
      this.setRunning(false);
    }
  }

  get sweeping() { return !!this.frame?.sweep && !this.frame.finished; }

  #swept() {
    const { rows } = this.sweeps.at(-1), missed = rows.filter((row) => !row.rest).length;
    this.scene.material.gamma = rows.at(-1).gamma;
    this.sidebar.renderPanel();
    this.notice(`The sweep is done.${missed ? ` At ${missed} of its ${rows.length} points the shell was not quite at rest.` : ''} Change the model and sweep again to compare.`);
  }

  // -------------------------------------------------------- changes by hand

  /** Change the mesh, or push the shell. A run goes on. what: one of the edits in js/worker.js */
  async edit(what, details = {}) {
    const done = await this.try(() => this.engine.send('edit', { what, ...details }));
    if (done) this.wake();
    return done;
  }

  shake() { return this.edit('shake', { amount: 0.05, seed: Math.floor(1e6 * Math.random()) }); }

  async undo() {
    await this.try(() => this.engine.send('undo'));
    this.wake();
  }

  /** A change that is part of a movement with the mouse: only the latest one counts while the worker is busy. */
  async drag(what, details, first) {
    const { dragged } = this, skipped = !first && dragged?.part === false;              // the first one was never sent, so this one takes its place
    this.dragged = { what, ...details, ...(skipped ? { vertex: dragged.vertex } : {}), part: !first && !skipped };
    if (this.dragging) return this.dragging;
    this.dragging = (async () => {
      while (this.dragged) {
        const next = this.dragged;
        this.dragged = null;
        await this.try(() => this.engine.send('edit', next));
        this.wake();
      }
      this.dragging = null;
    })();
    return this.dragging;
  }

  async letGo() {
    await this.dragging;
    await this.engine.send('release');
  }

  select(vertex = -1) {
    this.chosen = vertex;
    if (this.frame) this.show();
    this.emit('selection');
  }

  // ------------------------------------------------------------------ tools

  useTool(tool) {
    this.tool.cancel?.();
    this.tool = tool;
    this.viewer.invalidate();
    this.emit('tool');
    this.#showCaption();
  }

  paint(ink, viewer) {
    if (!this.tool.paint) return;
    ink.save();
    this.tool.paint(ink, viewer);
    ink.restore();
  }

  // --------------------------------------------------------------- messages

  /** A message over the picture; null takes it away. */
  notice(text, problem = false) {
    const box = $('notice');
    box.hidden = !text;
    box.classList.toggle('is-problem', problem);
    if (text) box.replaceChildren(h('span', {}, text), h('button', { type: 'button', class: 'notice__close', 'aria-label': 'Close message', onclick: () => this.notice(null) }, '×'));
  }

  #showCaption() {
    const box = $('caption');
    box.hidden = !this.tool.help;
    if (this.tool.help) box.replaceChildren(h('strong', {}, this.tool.label), h('span', {}, this.tool.help));
  }

  // ----------------------------------------------------------------- export

  fileName(what, extension) { return `webshell-${kindOfShell(this.scene)}-${this.frame?.status.vertices ?? 0}-${what}.${extension}`; }

  /** factor: how many times more pixels than on screen */
  savePicture(factor = 1) {
    const { picture, ratio } = this.viewer.compose(factor);
    drawLegends(picture.getContext('2d'), this, picture, ratio);
    picture.toBlob((blob) => download(this.fileName('picture', 'png'), blob), 'image/png');
  }

  async saveVertices() {
    const table = await this.engine.send('table'), names = Object.keys(table);
    this.#saveTable('vertices', names, table.id.map((_, i) => names.map((name) => (Number.isFinite(table[name][i]) ? table[name][i] : ''))));
  }

  /** Corners of all triangles, counterclockwise seen from outside */
  saveTriangles() {
    const { triangles } = this.viewer;
    this.#saveTable('triangles', ['a', 'b', 'c'], Array.from({ length: triangles.length / 3 }, (_, f) => [...triangles.subarray(3 * f, 3 * f + 3)]));
  }

  saveHistory() {
    const { rows } = this.history;
    if (rows.length) this.#saveTable('series', Object.keys(rows[0]), rows.map((row) => Object.values(row)));
  }

  saveSweeps() {
    const rows = this.sweeps.flatMap((sweep) => sweep.rows.map((row) => [sweep.name, ...Object.values(row)]));
    if (!rows.length) throw new Error('There is no sweep yet. Start one on the Method tab.');
    this.#saveTable('sweeps', ['model', ...Object.keys(this.sweeps.find((s) => s.rows.length).rows[0])], rows);
  }

  #saveTable(what, names, rows) { download(this.fileName(what, 'csv'), `${[names, ...rows].map((row) => row.join(',')).join('\n')}\n`, 'text/csv'); }

  surface() { return this.engine.send('surface'); }

  async saveObj() { download(this.fileName('surface', 'obj'), objFile(await this.surface())); }

  /** The mesh and a script that relaxes it with ActiveShells itself */
  async saveMesh() { download(this.fileName('mesh', 'json'), JSON.stringify(meshFile(await this.surface())), 'application/json'); }
  async saveScript() { download(this.fileName('run', 'py'), script(this.scene, await this.surface(), this.fileName('mesh', 'json')), 'text/x-python'); }

  /** The scene with the shell as it is now */
  async present() {
    const scene = clone(this.scene);
    scene.saved = await this.surface();
    scene.system.shape = 'saved';
    return { ...scene, id: 'free' };
  }

  /** The main settings in one line, for a picture */
  describe() {
    const { status: s } = this.frame, { key, name } = shapeMeasure(this.scene), { material } = this.scene;
    return ['Shell Explorer', `${s.vertices} vertices`, `γ = ${format(s.gamma)}`, STRETCHING[material.stretching].label, BENDING[material.bending].label, `E = ${format(s.energy, 4)} κ`, `${name} ${format(s[key])}`].join(' · ');
  }

  get closed() { return closed(this.scene); }
  get thresholds() { return thresholds(this.scene); }

  setTheme(theme) {
    document.documentElement.dataset.theme = theme;
    try { localStorage.setItem('shellExplorer.theme', theme); } catch { /* storage can be switched off */ }
    $('themeToggleBtn').innerHTML = icon(theme === 'dark' ? 'theme-light' : 'theme-dark', 18);
    this.viewer.readTheme();
    this.#refresh();
  }
}
