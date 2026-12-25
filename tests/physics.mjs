// The WebAssembly engine, as the page uses it, against results that are known. The native engine has more tests of its own.
//
//   node tests/physics.mjs [group ...]

import { near, ok, relax, runGroups, sceneOf, shellOf } from './common.mjs';

const rested = (set, base) => { const s = shellOf(sceneOf(set, base));  relax(s, 60000);  ok(s.finished(), `at rest with ${JSON.stringify(set)}`);  return s; };
const limit = (a, b) => (a[0] ** 2 * a[1] - b[0] ** 2 * b[1]) / (a[0] ** 2 - b[0] ** 2);        // errors like 1/m^2

await runGroups({
  buckling() {                                               // Lidmar, Mirny and Nelson, Phys. Rev. E 68, 051910 (2003)
    const at = (gamma) => { const s = rested({ 'system.m': 6, 'material.gamma': gamma }), { roughness, energy } = s.status();  s.delete();  return { roughness, energy }; };
    const [small, middle, large, huge] = [50, 300, 3000, 1e5].map(at);
    ok(small.roughness < 1e-5 && middle.roughness > 1e-4 && large.roughness > 1.5e-3, 'round below the transition, faceted above it');
    ok(huge.roughness < 0.00262, 'less aspherical than a perfect icosahedron');
    // Below the transition the energy grows like gamma, above it only like its logarithm
    ok(large.energy < 0.4 * (small.energy + ((middle.energy - small.energy) * 2950) / 250), 'buckling saves most of the energy of stretching');
    ok(huge.energy - large.energy < 5, 'and a shell that is much larger needs little more');
  },
  charges() {                                                // Euler
    for (const [m, n] of [[1, 0], [2, 1], [3, 3], [7, 2]]) {
      const s = shellOf(sceneOf({ 'system.m': m, 'system.n': n })), t = s.status();
      ok(t.vertices === 10 * (m * m + m * n + n * n) + 2 && t.charge === 12 && t.counts[2] === 12, `(${m}, ${n}) has twelve five-fold vertices`);
      s.delete();
    }
  },
  convergence: () => {                                       // two ways to calculate the curvature, one answer
    const limits = ['area_gradient', 'laplacian'].map((bending) => {
      const [a, b] = [16, 20].map((m) => { const s = rested({ 'system.m': m, 'material.gamma': 1000, 'material.stretching': 'cauchy_green', 'material.bending': bending }), { energy } = s.status();  s.delete();  return [m, energy]; });
      return limit(b, a);
    });
    near(limits[0], limits[1], 0.5, 'the energy of an infinitely fine shell with both models');
    near(limits[0], 41.9, 0.5, 'its value');
  },
  refining() {
    const s = rested({ 'system.m': 1, 'system.noise': 0, 'material.gamma': 1000, 'material.stretching': 'cauchy_green', 'material.bending': 'area_gradient' }), area = s.status().rest_area, energies = [s.status().energy];
    for (let k = 0; k < 5; k++) { ok(!s.refine(), 'refined');  relax(s, 60000);  energies.push(s.status().energy); }
    near(s.status().rest_area, area, 1e-9 * area, 'the area at rest stays');
    near(s.status().gamma, 1000, 1e-6, 'gamma stays');
    [30.3, 37.4, 43.2, 45.5, 44.3, 42.8].forEach((e, k) => near(energies[k], e, 0.06, `energy ${k} in the text of the example`));
  },
  growing() {                                                // a grown shell is the same as one that was made large
    const small = shellOf(sceneOf({ 'system.m': 4, 'material.gamma': 100, 'growth.grow': true, 'growth.growth_rate': 5, 'growth.growth_limit': 3, 'material.stretching': 'cauchy_green' }));
    relax(small, 60000);
    const large = rested({ 'system.m': 4, 'material.gamma': 900, 'material.stretching': 'cauchy_green' }), a = small.status(), b = large.status();
    near(a.gamma, 900, 1e-3, 'gamma grows with the area');
    near(a.energy, b.energy, 1e-3, 'energy');
    near(a.roughness, b.roughness, 1e-6, 'asphericity');
  },
  deflation() {
    const s = rested({ 'system.m': 8, 'system.rest': 'built', 'material.gamma': 3000, 'material.keep_volume': true, 'material.volume': 0.7, 'material.volume_rate': 10 }), t = s.status();
    near(t.volume, 0.7, 1e-6, 'volume');
    ok(t.roughness > 0.02 && t.stretching < 0.5 * t.energy, 'dimples, with most of the energy in bending');
  },
  remeshing() {
    const s = shellOf(sceneOf({ 'system.m': 8, 'system.rest': 'built', 'system.stretch': 2, 'material.gamma': 300, 'material.stretching': 'cauchy_green', 'material.bending': 'area_gradient' }));
    const { quality, rest_area } = s.status();
    for (let k = 0; k < 4; k++) s.remesh();
    const t = s.status();
    ok(t.flips + t.splits + t.collapses > 100 && t.quality > quality, `many changes and better triangles: ${quality.toFixed(2)} to ${t.quality.toFixed(2)}`);
    near(t.rest_area / rest_area, 1, 0.02, 'the area at rest hardly changes');
    relax(s, 60000);
    ok(s.finished() && s.status().roughness < 1e-5 && s.status().charge === 12, 'the new mesh still remembers the sphere');
  },
});
process.exit();
