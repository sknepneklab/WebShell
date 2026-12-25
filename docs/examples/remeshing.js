export default {
  id: 'remeshing',
  label: 'Remeshing',
  look: 'front',
  scene: {
    system: { shape: 'sphere', m: 8, n: 0, rest: 'built', stretch: 2 }, material: { gamma: 300, stretching: 'cauchy_green', bending: 'area_gradient' }, method: { speed: 1 }, remeshing: { remesh: false }, view: { colour: 'quality', graph: 'energy' },
  },
  guide: {
    intro: 'This sphere has been pulled to twice its length. The colours show the quality of the triangles: 1 is equilateral, and long thin ones are bad. Give it a new mesh, and then let it go.',
    sections: [
      {
        title: 'What to do',
        body: ['Press <b>Remesh</b> a few times and watch the triangles. Then press <b>Run</b>. The shell becomes a sphere again, although hardly any triangle is still the old one: the new ones have inherited the shape that the shell wants to have.'],
        tries: [
          { label: 'Remesh', run: (app) => app.edit('remesh'), start: false }, { label: 'Let it go', set: { 'method.speed': 1 } },
          { label: 'Start again', set: { 'system.stretch': 2 }, fresh: true, start: false },
        ],
      },
      {
        title: 'Step by step',
        list: ['<b>Split</b> edges that are too long.', '<b>Remove</b> edges that are too short.', '<b>Flip</b> edges where that makes the angles more even.'],
        tries: [
          { label: 'Split long edges', run: (app) => app.edit('splitLong'), start: false }, { label: 'Remove short edges', run: (app) => app.edit('collapseShort'), start: false }, { label: 'Even out the angles', run: (app) => app.edit('equalise'), start: false },
        ],
      },
      {
        title: 'New defects',
        body: ['The new mesh has more vertices with five and seven neighbours. For this shell they are only a matter of the mesh: the triangles know their shape at rest, so the defects make no stress. In the first example, where all edges want to be equally long, a defect does make stress.', 'The sum of all charges is still 12. Euler’s formula leaves no choice.'],
        tries: [{ label: 'Remesh while it runs', set: { 'system.stretch': 2, 'remeshing.remesh': true, 'remeshing.remesh_every': 10 }, fresh: true }, { label: 'Only after a run', set: { 'remeshing.remesh': false }, start: false }],
      },
    ],
    references: ['botsch2004', 'efrati2009'],
  },
};
