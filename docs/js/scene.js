// A scene is everything needed to set up the page: shape, material, method, growth, remeshing, view.
// Examples, saved files and the page itself all use this one format.
//
// Energies are in units of the bending rigidity, and lengths in units of the edges of the lattice. The Föppl–von Kármán
// number gamma = Y size² / kappa says how stiff the shell is; the size is the radius, or half the width of a sheet.

export const FORMAT = 'webshell-scene';
export const VERSION = 1;

export function defaultScene() {
  return {
    format: FORMAT,
    version: VERSION,
    id: 'free',
    label: 'Free exploration',
    // saved: a shell as it was at one moment, for system.shape = 'saved'
    saved: null,
    system: { shape: 'sphere', m: 6, n: 0, sectors: 5, radius: 12, round: true, length: 40, width: 12, rest: 'lattice', stretch: 1, bend: 0, noise: 0.01, seed: 1 },
    material: { gamma: 1000, stretching: 'springs', bending: 'normals', poisson: 0.333, curvature: 0, keep_volume: false, volume: 1, volume_rate: 2, rim_held: false },
    method: { name: 'fire', speed: 5, step: 1, tolerance: 1e-6, temperature: 0.01 },
    growth: { grow: false, where: 'everywhere', spot: 0.3, growth_rate: 1, growth_limit: 2 },
    remeshing: { remesh: false, remesh_every: 50, edge: 1, shortest: 0.6, longest: 1.5 },
    sweep: { from: 10, to: 100000, points: 17 },
    hand: { width: 2, amount: 0.2 },
    view: {
      colour: 'plain', map: 'viridis', shading: 'smooth', mesh: true, balls: 'defects', size: 1, surface: 1, labels: 'none',
      fog: 0.2, perspective: true, spin: false, graph: 'none', background: 'paper',
    },
  };
}

// Limits of every number. The controls use them, and so does the check of a loaded file.
export const LIMITS = {
  system: { m: [0, 34], n: [0, 34], sectors: [4, 9], radius: [2, 45], length: [2, 200], width: [2, 80], stretch: [0.3, 4], bend: [-1, 1], noise: [0, 0.3], seed: [0, 1000000] },
  material: { gamma: [0, 1e7], poisson: [-0.9, 0.9], curvature: [-20, 20], volume: [0.05, 3], volume_rate: [0.01, 50] },
  method: { speed: [1, 2000], step: [0.01, 1.5], tolerance: [1e-10, 0.01], temperature: [0, 100] },
  growth: { spot: [0.02, 3], growth_rate: [-20, 20], growth_limit: [0.2, 20] },
  remeshing: { remesh_every: [1, 5000], edge: [0.05, 20], shortest: [0.1, 0.95], longest: [1.05, 4] },
  sweep: { from: [0.1, 1e7], to: [0.1, 1e7], points: [2, 200] },
  hand: { width: [0.3, 20], amount: [0.01, 1] },
  view: { size: [0.2, 3], surface: [0, 1], fog: [0, 1] },
};
const WHOLE = { system: ['m', 'n', 'sectors', 'seed'], method: ['speed'], remeshing: ['remesh_every'], sweep: ['points'] };

export const STRETCHING = {
  springs: { label: 'Springs along the edges', force: 'harmonic', text: 'Every edge is a spring. This is the usual model of a triangular lattice, and its Poisson ratio is always 1/3.' },
  cauchy_green: { label: 'Cauchy–Green strain', force: 'tangent_stress', text: 'Each triangle is a piece of a continuous sheet with Young’s modulus <i>Y</i> and Poisson’s ratio <i>ν</i>. Strain is measured by the right Cauchy–Green tensor and compared with the shape at rest.' },
  neo_hookean: { label: 'Neo-Hookean', force: 'tangent_stress', text: 'A rubber-like sheet. For small strain it is the same as the model before; when it is pulled hard or squeezed it behaves better.' },
};
export const BENDING = {
  normals: { label: 'Angles between triangles', force: 'bending_sn', text: 'The model of Seung and Nelson: neighbouring triangles want to have the same normal. It contains a rigidity for Gaussian curvature, −4<i>κ</i>/3 here, which matters for sheets with a rim.' },
  area_gradient: { label: 'Mean curvature, area gradient', force: 'bending_star_perp', text: 'Helfrich’s energy with the mean curvature from the gradient of the area. There is no cost for Gaussian curvature.' },
  laplacian: { label: 'Mean curvature, Laplacian', force: 'bending_GK', text: 'Helfrich’s energy with the mean curvature from the Laplace operator on the mesh, after Gompper and Kroll. There is no cost for Gaussian curvature.' },
  none: { label: 'None', text: 'The sheet folds at no cost.' },
};

const CHOICES = {
  system: { shape: ['sphere', 'disc', 'sheet', 'saved'], rest: ['lattice', 'built'] },
  material: { stretching: Object.keys(STRETCHING), bending: Object.keys(BENDING) },
  method: { name: ['fire', 'brownian'] },
  growth: { where: ['everywhere', 'centre', 'rim'] },
  view: {
    colour: ['plain', 'neighbours', 'curvature', 'gauss', 'height', 'strain', 'shear', 'tension', 'stretching', 'bending', 'growth', 'quality', 'force'], map: ['viridis', 'blues'],
    shading: ['smooth', 'facets'], balls: ['none', 'defects', 'all'], labels: ['none', 'index', 'neighbours'],
    graph: ['none', 'energy', 'shape', 'sweep', 'curve', 'path', 'vertices', 'force'], background: ['paper', 'white', 'black'],
  },
};

export const GROUPS = ['system', 'material', 'method', 'growth', 'remeshing', 'sweep', 'hand', 'view'];
export const clone = (value) => JSON.parse(JSON.stringify(value));

function readSaved(saved) {
  const bad = (what) => new Error(`The shell in this file is not complete: ${what}.`);
  if (typeof saved !== 'object' || Array.isArray(saved)) throw bad('it has no parts');
  if (!['sphere', 'disc', 'sheet'].includes(saved.kind) || !(saved.size > 0)) throw bad('its kind or its size is missing');
  for (const key of ['places', 'home', 'grown', 'triangles', 'rest']) if (!Array.isArray(saved[key]) || !saved[key].every(Number.isFinite)) throw bad(`“${key}” should be a list of numbers`);
  const n = saved.places.length / 3;
  if (!Number.isInteger(n) || saved.home.length !== 3 * n || saved.grown.length !== n || saved.triangles.length % 3 || saved.rest.length !== saved.triangles.length) throw bad('the lists do not fit together');
  return saved;
}

/** Fill a partial scene up with defaults and check it. Throws with a reason the user can read. */
export function readScene(source) {
  if (!source || typeof source !== 'object' || Array.isArray(source)) throw new Error('This file does not contain a scene.');
  if (source.format !== FORMAT) throw new Error(`This is not a ${FORMAT} file.`);
  if (source.version !== VERSION) throw new Error(`Version ${source.version} of the scene format is not supported.`);
  const scene = defaultScene();
  for (const key of ['id', 'label']) if (typeof source[key] === 'string') scene[key] = source[key].slice(0, 120);
  if (source.saved) scene.saved = readSaved(source.saved);
  for (const group of GROUPS) {
    const given = source[group] ?? {};
    if (typeof given !== 'object') throw new Error(`"${group}" is not a group of settings.`);
    for (const [key, value] of Object.entries(given)) {
      if (!Object.hasOwn(scene[group], key)) throw new Error(`Unknown setting: ${group}.${key}`);
      const expected = typeof scene[group][key];
      if (typeof value !== expected) throw new Error(`${group}.${key} should be a ${expected}.`);
      const limits = LIMITS[group]?.[key];
      if (limits && !(value >= limits[0] && value <= limits[1])) throw new Error(`${group}.${key} must be between ${limits[0]} and ${limits[1]}.`);
      if (WHOLE[group]?.includes(key) && !Number.isInteger(value)) throw new Error(`${group}.${key} must be a whole number.`);
      const choices = CHOICES[group]?.[key];
      if (choices && !choices.includes(value)) throw new Error(`${group}.${key} must be one of: ${choices.join(', ')}.`);
      scene[group][key] = value;
    }
  }
  if (scene.system.shape === 'sphere' && scene.system.m + scene.system.n === 0) throw new Error('m and n cannot both be 0.');
  if (scene.system.shape === 'saved' && !scene.saved) throw new Error('There is no saved shell in this scene.');
  return scene;
}

// What a scene means

/** The kind of shell, also of one that was saved */
export const kindOfShell = ({ system, saved }) => (system.shape === 'saved' ? saved.kind : system.shape);
export const closed = (scene) => kindOfShell(scene) === 'sphere';
/** Number of vertices of the sphere (m, n) of Caspar and Klug */
export const icosahedral = (m, n) => 10 * (m * m + m * n + n * n) + 2;

/** The number that says how far a shell is from round or flat: its name in the status, and in words */
export const shapeMeasure = (scene) => (closed(scene)
  ? { key: 'roughness', name: 'asphericity', label: 'Asphericity', log: true, text: 'Variance of the distance from the centre, divided by the square of its mean. It is 0 for a perfect sphere.' }
  : { key: 'height', name: 'height', label: 'Height', log: false, text: 'Typical distance from the best plane, divided by the size. It is 0 for a flat sheet.' });

/** Values at which a shell is known to buckle, for the shape in this scene: [{ x, name }] */
export function thresholds(scene) {
  const kind = kindOfShell(scene), { sectors } = scene.system;
  if (kind === 'sphere') return [{ x: 154, name: '154' }];
  if (kind === 'disc' && scene.system.shape === 'disc') return { 5: [{ x: 154, name: '154' }], 7: [{ x: 192, name: '192' }] }[sectors] ?? [];
  return [];
}
