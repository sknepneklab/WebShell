// From a scene to a shell of the engine. The worker uses this, and so do the tests.

/** Functions of the engine that can fail return what went wrong, or an empty text. */
export const check = (problem) => { if (problem) throw new Error(problem); };

/** Give a shell the material, method, growth and remeshing of a scene. */
export function apply(shell, { material, method, growth, remeshing }) {
  const { name, speed, ...rest } = method;
  check(shell.settings({ ...material, ...rest, method: name, ...growth, ...remeshing }));
}

/** Give a shell the shape of a scene and all of its settings. */
export function make(shell, scene) {
  const { shape, m, n, sectors, radius, round, length, width, rest, stretch, bend, noise, seed } = scene.system, saved = shape === 'saved';
  if (shape === 'sphere') check(shell.sphere(m, n));
  else if (shape === 'disc') check(shell.disc(sectors, radius, round));
  else if (shape === 'sheet') check(shell.sheet(length, width));
  else check(shell.from(scene.saved));
  check(shell.load(!saved && rest === 'built'));
  apply(shell, scene);
  if (saved) return;
  if (stretch !== 1) check(shell.stretch(stretch));
  if (bend) check(shell.bend(bend));
  if (noise) check(shell.shake(noise, seed));
}
