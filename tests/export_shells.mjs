// Writes shells and their scripts for the original ActiveShells, as the page exports them, for tests/activeshells.py.
//
//   node tests/export_shells.mjs <folder>

import { mkdirSync, writeFileSync } from 'node:fs';
import { meshFile, script } from '../docs/js/export.js';
import { sceneOf, shellOf } from './common.mjs';

const folder = process.argv[2];
mkdirSync(folder, { recursive: true });
for (const [shape, set] of Object.entries({ sphere: { 'system.m': 4, 'system.n': 1 }, disc: { 'system.shape': 'disc', 'system.sectors': 5, 'system.radius': 8, 'system.bend': 0.1 } }))
  for (const stretching of ['springs', 'cauchy_green', 'neo_hookean', 'soft']) for (const bending of ['normals', 'area_gradient', 'laplacian', 'none']) {
    const soft = stretching === 'soft', name = `${shape}-${stretching}-${bending}`;                      // soft: almost only bending
    const scene = sceneOf({ ...set, 'system.noise': 0.03, 'material.gamma': soft ? 1e-6 : 200, 'material.stretching': soft ? 'springs' : stretching, 'material.bending': bending, 'material.curvature': 0.5 });
    const shell = shellOf(scene), surface = shell.surface();
    writeFileSync(`${folder}/${name}.json`, JSON.stringify(meshFile(surface)));
    writeFileSync(`${folder}/${name}.py`, script(scene, surface, `${name}.json`));
    writeFileSync(`${folder}/${name}.expected`, String(shell.status().energy));
    shell.delete();
  }
process.exit();
