// The parts of the page that work without a page: scenes, examples, files, and the worker with all of its commands.
//
//   node tests/page.mjs [group ...]

import { existsSync, readFileSync, readdirSync } from 'node:fs';
import { EXAMPLES } from '../docs/examples/index.js';
import { meshFile, objFile, script } from '../docs/js/export.js';
import { REFERENCES } from '../docs/js/references.js';
import { clone, defaultScene, readScene } from '../docs/js/scene.js';
import { near, ok, runGroups, sceneOf, startWorker } from './common.mjs';

const worker = await startWorker(), { send, until } = worker;
const status = () => worker.frame.status;
const refusedBy = (promise) => promise.then(() => '', (error) => error.message);
const refused = (action) => { try { action(); } catch (error) { return error.message; } return ''; };
const example = (id) => sceneOf({}, EXAMPLES.find((e) => e.id === id).scene);
const fast = (scene) => { scene.method.speed = 2000;  return scene; };
const settle = async (seconds) => { await send('run');  return (await until((f) => f.finished || f.stopped, seconds)).status; };
const sweep = async (gammas) => { await send('sweep', { gammas });  return (await until((f) => f.swept || f.stopped)).sweep.rows; };

// What the text of an example says has to be true
const claims = {
  sphere: (s) => ok(s.roughness > 1.4e-3 && s.roughness < 1.8e-3, 'the sphere is an icosahedron'),
  fivefold: (s) => ok(s.height > 0.15 && s.counts[2] === 1, 'the disc is a cone'),
  sevenfold: (s) => ok(s.height > 0.2 && s.counts[4] === 1, 'the disc is a saddle'),
  deflation: (s) => { near(s.volume, 0.7, 1e-6, 'the volume');  ok(s.roughness > 0.01, 'the ball has dimples'); },
  refinement: (s) => ok(s.vertices === 12, 'it starts with twelve vertices'),
  growing: (s) => { near(s.gamma, 1500, 1e-3, 'gamma after growth');  ok(s.counts[2] === 12 && s.vertices > 1500 && s.charge === 12, 'a large shell with twelve defects'); },
  leaf: (s) => ok(s.height > 0.15 && s.charge === 6, 'the leaf has waves'),
  ripples: (s) => ok(s.height > 0.03 && s.charge === 6, 'the strip has ripples'),
  remeshing: (s) => ok(s.roughness < 1e-5, 'the sphere is round again'),
  free: (s) => ok(s.vertices === 282, 'the sphere (4, 2)'),
};
const run = (ids) => async () => {
  for (const id of ids) {
    await send('create', { scene: fast(example(id)) });
    const s = await settle();
    ok(s.finished, `${id} comes to rest: ${s.message}`);
    claims[id](s);
  }
};

await runGroups({
  texts() {
    ok(new Set(EXAMPLES.map((e) => e.id)).size === EXAMPLES.length, 'examples have different names');
    for (const e of EXAMPLES) {
      ok(claims[e.id], `there is a test for ${e.id}`);
      for (const { title, body = [], list = [], tries = [] } of e.guide.sections) {
        ok(title && body.length + list.length + tries.length > 0, `${e.id}: a section with content`);
        for (const t of tries) {
          const problem = refused(() => sceneOf(t.set ?? {}, e.scene));
          ok(!problem, `${e.id}, ${t.label}: ${problem}`);
        }
      }
      for (const key of e.guide.references ?? []) ok(REFERENCES[key], `${e.id}: reference ${key}`);
    }
  },
  examples: run(['sphere', 'fivefold', 'sevenfold', 'refinement', 'remeshing', 'free']),
  deflation: run(['deflation']),
  growing: run(['growing']),
  leaf: run(['leaf']),
  ripples: run(['ripples']),

  async buttons() {                                          // every button of the guide leads to a shell that runs
    for (const e of EXAMPLES) for (const { tries = [] } of e.guide.sections) for (const t of tries) {
      if (!t.set) continue;
      const problem = await refusedBy((async () => {
        await send('create', { scene: fast(sceneOf(t.set, e.scene)) });
        await send('step', { steps: 60 });
      })());
      ok(!problem && Number.isFinite(status().energy) && worker.frame.positions.every(Number.isFinite), `${e.id}, ${t.label}: ${problem}`);
    }
  },

  async sweeps() {
    const five = example('fivefold');
    await send('create', { scene: five });
    let rows = await sweep([80, 100, 110, 120, 125, 130, 300]);
    ok(rows.length === 7 && rows.every((r) => r.rest), 'every point of the sweep comes to rest');
    ok(rows[2].height < 1e-3 && rows[3].height > 0.04, 'the round disc buckles between 110 and 120, also when it was flat before');
    const [a, b, c] = rows.slice(3, 6), slope = (b.height ** 2 - a.height ** 2) / (b.gamma - a.gamma), zero = a.gamma - a.height ** 2 / slope;
    ok(zero > 110 && zero < 118, `the square of the height goes to zero at ${zero.toFixed(1)}`);
    near(c.height ** 2, slope * (c.gamma - zero), 0.1 * c.height ** 2, 'the height grows like a square root');
    const down = await sweep([130, 125, 120, 110]);
    ok([c, b, a].every((r, i) => Math.abs(down[i].height - r.height) < 1e-3) && down[3].height < 1e-3, 'the way back is the same');
    ok(rows.every((r, i) => !i || r.energy > rows[i - 1].energy), 'the energy grows with gamma');
    near(status().gamma, 110, 1e-9, 'the shell stays at the last point');
    for (const [gamma, height] of [[80, 0], [150, 0.12], [80, 0], [1000, 0.2]]) {         // the buttons in the guide, one after the other
      five.material.gamma = gamma;
      await send('settings', { scene: five });
      near((await settle()).height, height, 0.02, `height at ${gamma}`);
    }

    five.material.bending = 'area_gradient';
    await send('settings', { scene: five });
    rows = await sweep([160, 300]);
    ok(rows[0].height < 1e-3 && rows[1].height > 0.08, 'without a rigidity for Gaussian curvature it buckles later');

    await send('create', { scene: example('sphere') });
    rows = await sweep([50, 200, 1000, 10000]);
    ok(rows[0].roughness < 1e-5 && rows[2].roughness > 100 * rows[0].roughness && rows[3].roughness > rows[2].roughness, 'the sphere becomes an icosahedron');
    await send('sweep', { gammas: [10, 20, 30] });
    await send('create', { scene: example('sphere') });
    ok(!worker.frame.sweep && !worker.frame.running, 'a new shell ends a sweep');
  },

  async hands() {
    await send('create', { scene: sceneOf({ 'system.m': 4, 'material.gamma': 300, 'method.speed': 100 }) });
    await settle();
    const before = status(), first = [...worker.frame.positions];
    const edge = [...worker.frame.triangles.subarray(30, 32)];
    await send('edit', { what: 'split', edge });
    ok(status().vertices === 163 && worker.frame.undo === 1, 'a split adds a vertex');
    await send('edit', { what: 'flip', edge: [...worker.frame.triangles.subarray(300, 302)] });
    ok(status().flips === before.flips + 1 && status().charge === 12, 'a flip');
    await send('edit', { what: 'collapse', edge: [...worker.frame.triangles.subarray(600, 602)] });
    ok(status().vertices === 162 && worker.frame.renumbered, 'a collapse takes one out, and the page is told that numbers have changed');
    const problem = await refusedBy(send('edit', { what: 'split', edge: [0, 100] }));
    ok(problem.includes('neighbours') && worker.frame.undo === 3 && status().vertices === 162, `what is refused changes nothing: ${problem}`);
    for (let k = 0; k < 3; k++) await send('undo');
    ok(worker.frame.undo === 0 && worker.frame.positions.every((x, i) => Math.abs(x - first[i]) < 1e-6), 'everything is taken back');
    near(status().energy, before.energy, 1e-6, 'and the energy is the same');

    const to = first.slice(0, 3).map((x) => 1.5 * x);
    await send('edit', { what: 'pull', vertex: 0, to, width: 2 });
    await send('edit', { what: 'pull', vertex: -1, to: to.map((x) => 1.1 * x), width: 2, part: true });
    await send('run');
    await until((f) => f.status.steps > before.steps + 300);
    ok([0, 1, 2].every((k) => Math.abs(worker.frame.positions[k] - 1.1 * to[k]) < 1e-5), 'a vertex that is held stays there');
    ok(worker.frame.running && status().energy > before.energy + 1 && worker.frame.undo === 1, 'the shell pulls back, and the pull counts once');
    await send('release');
    await until((f) => f.finished);
    near(status().energy, before.energy, 1e-3, 'after letting go the shell is as before');

    await send('show', { values: ['growth'], chosen: 5 });
    await send('edit', { what: 'swell', vertex: 5, width: 2, amount: 0.3 });
    near(worker.frame.values.growth[5], Math.exp(0.3), 1e-6, 'the brush makes the material grow');
    near(worker.frame.chosen.growth, Math.exp(0.3), 1e-6, 'and the page gets the numbers of the chosen vertex');
    for (const what of ['refine', 'remesh', 'splitLong', 'collapseShort', 'equalise']) ok(!(await refusedBy(send('edit', { what }))), what);
    for (const [what, more] of [['shake', { amount: 0.05, seed: 3 }], ['stretch', { factor: 1.3 }]]) ok(!(await refusedBy(send('edit', { what, ...more }))), what);
    ok(status().charge === 12 && status().vertices - status().edges + status().faces === 2, 'it is still a closed shell');
    await send('show', { values: [], chosen: -1 });
  },

  async moving() {                                           // changes while it runs, with remeshing, and one vertex held
    await send('create', { scene: sceneOf({ 'system.m': 5, 'material.gamma': 500, 'remeshing.remesh': true, 'remeshing.remesh_every': 10, 'method.speed': 20 }) });
    await send('run');
    const from = [...worker.frame.positions.subarray(0, 3)];
    for (let k = 0; k < 30; k++) {
      await send('edit', { what: 'pull', vertex: k ? -1 : 0, to: from.map((x) => x * (1 + 0.04 * k)), width: 1.5, part: k > 0 });
      const { steps } = status();
      await until((f) => f.status.steps > steps);
    }
    ok(status().splits > 0 && status().vertices > 252, 'the mesh gets new vertices where it is pulled');
    ok(status().charge === 12 && status().quality > 0.4, `and stays in order: quality ${status().quality.toFixed(3)}`);
    await send('release');
    const scene = sceneOf({ 'system.m': 5, 'material.gamma': 100, 'material.bending': 'laplacian', 'material.stretching': 'neo_hookean', 'remeshing.remesh': true, 'method.speed': 50 });
    await send('settings', { scene });
    const s = await settle();
    ok(s.finished && s.charge === 12, 'with another model it comes to rest');
    scene.material.gamma = 5000;
    await send('settings', { scene });
    ok(!worker.frame.status.finished, 'a new material wakes the shell');
  },

  async refusals() {
    await send('create', { scene: sceneOf({ 'system.m': 3 }) });
    const { energy } = status();
    const large = clone(defaultScene());
    large.system.m = 40;
    ok(refused(() => readScene(large)), 'a sphere that is too large for the page');
    const sheet = sceneOf({ 'system.shape': 'sheet', 'system.length': 200, 'system.width': 80 }), problem = await refusedBy(send('create', { scene: sheet }));
    ok(problem && status().vertices === 92 && status().energy === energy, `too many vertices, and the old shell stays: ${problem}`);
    for (const [what, change] of Object.entries({
      format: (x) => { x.format = 'x'; }, version: (x) => { x.version = 9; }, number: (x) => { x.material.gamma = -1; }, whole: (x) => { x.system.m = 1.5; }, word: (x) => { x.method.name = 'magic'; },
      type: (x) => { x.view.mesh = 'yes'; }, unknown: (x) => { x.view.sound = true; }, nothing: (x) => { x.system.m = x.system.n = 0; }, saved: (x) => { x.system.shape = 'saved'; }, broken: (x) => { x.saved = { kind: 'sphere', size: 1 }; },
    })) {
      const bad = clone(defaultScene());
      change(bad);
      ok(refused(() => readScene(bad)), `a scene with a wrong ${what} is refused`);
    }
  },

  async saving() {
    const start = sceneOf({ 'system.m': 4, 'material.gamma': 800, 'material.keep_volume': true, 'material.volume': 0.85, 'material.volume_rate': 10, 'growth.grow': true, 'growth.where': 'centre', 'growth.growth_limit': 1.3, 'growth.growth_rate': 5, 'method.speed': 200 });
    await send('create', { scene: start });
    await settle();
    const before = status(), scene = clone(start);
    scene.saved = await send('surface');
    scene.system.shape = 'saved';
    const read = readScene(JSON.parse(JSON.stringify(scene)));
    await send('create', { scene: read });
    for (const key of ['energy', 'volume', 'grown', 'gamma', 'rest_area']) near(status()[key], before[key], 1e-9 * Math.abs(before[key]), `${key} of a shell that was saved`);
    await settle();
    near(status().energy, before.energy, 1e-3, 'it is still at rest');
    const table = await send('table');
    ok(Object.values(table).every((list) => list.length === 162), 'the table has a value for every vertex');
  },

  async exports() {
    for (const set of [{ 'system.m': 3 }, { 'system.shape': 'disc', 'system.radius': 6 }]) {
      await send('create', { scene: sceneOf(set) });
      const u = await send('surface'), s = status(), { mesh } = meshFile(u), obj = objFile(u).split('\n');
      ok(mesh.vertices.length === s.vertices && mesh.edges.length === s.edges && mesh.faces.length === s.faces, 'the mesh for ActiveShells is complete');
      ok(mesh.faces.every(({ properties: { G } }) => Math.abs(G[0][0] - 1) < 1e-9 && Math.abs(G[0][1] - 0.5) < 1e-9 && Math.abs(G[1][1] - 1) < 1e-9), 'equilateral triangles have the right metric');
      ok(obj.filter((l) => l.startsWith('v ')).length === s.vertices && obj.filter((l) => l.startsWith('f ')).length === s.faces, 'the OBJ file is complete');
      for (const stretching of ['springs', 'cauchy_green', 'neo_hookean']) for (const bending of ['normals', 'area_gradient', 'laplacian', 'none']) {
        const text = script(sceneOf({ ...set, 'material.stretching': stretching, 'material.bending': bending }), u, 'mesh.json');
        ok(!/undefined|NaN/.test(text), `script for ${stretching} and ${bending}`);
      }
    }
  },

  files() {
    const root = new URL('../docs/', import.meta.url), html = readFileSync(new URL('index.html', root), 'utf8');
    for (const [, path] of html.matchAll(/(?:src|href)="(\.?\/?[^":#]+)"/g)) ok(existsSync(new URL(path, root)), path);
    const icons = readFileSync(new URL('js/ui/icons.js', root), 'utf8');
    for (const name of readdirSync(root, { recursive: true }).filter((f) => f.endsWith('.js'))) {
      const at = new URL(name, root), text = readFileSync(at, 'utf8');
      for (const [, path] of text.matchAll(/^(?:import|export) .*from '(\..*)';$/gm)) ok(existsSync(new URL(path, at)), `${name} needs ${path}`);
      for (const [, icon] of text.matchAll(/\bicon\('([a-z-]+)'/g)) ok(icons.includes(`'${icon}':`), `${name} needs the icon ${icon}`);
      ok(!/thomson/i.test(text.replace(/^\s*(\/\/|\*).*$/gm, '').replace(/Thomson Explorer/g, '')), `${name} has nothing left from its sibling`);
    }
  },
});
process.exit();
