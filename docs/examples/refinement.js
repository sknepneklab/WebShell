export default {
  id: 'refinement',
  label: 'Refinement',
  scene: {
    system: { shape: 'sphere', m: 1, n: 0, noise: 0 }, material: { gamma: 1000, stretching: 'cauchy_green', bending: 'area_gradient' }, method: { speed: 5 }, view: { colour: 'bending', graph: 'energy' },
  },
  guide: {
    intro: 'A mesh with few triangles gives a rough answer. Here you start with an icosahedron of twelve vertices, and refine it step by step while the shell stays the same.',
    sections: [
      {
        title: 'What to do',
        body: ['Refine the shell a few times, and let it come to rest each time. Each refinement puts a vertex into every triangle and flips the old edges. There are three times as many triangles then: 12, 32, 92, 272, 812 and 2432 vertices.'],
        tries: [{ label: 'Refine', run: (app) => app.edit('refine') }, { label: 'Refine three times', run: async (app) => { for (let k = 0; k < 3; k++) await app.edit('refine'); } }, { label: 'Start again', set: { 'system.m': 1 }, fresh: true, start: false }],
      },
      {
        title: 'What stays, and what changes',
        list: [
          'There are always twelve vertices with five neighbours. All new ones have six.',
          'The area at rest stays exactly the same, and so does <i>γ</i>. The new triangles inherit the shape that the old ones wanted to have.',
          'The energy rises at first, because a rough mesh cannot make the sharp corners. Then it settles: 45.5, 44.3 and 42.8 <i>κ</i> for the last three. Even finer shells approach 42 <i>κ</i>.',
        ],
      },
      {
        title: 'Which model for this?',
        body: ['The model with the Cauchy–Green strain describes a piece of material, whatever the size of the triangles. Springs also do well here, but only when the triangles are nearly equilateral.'],
        tries: [{ label: 'Flip an edge by hand', run: (app) => app.useTool(app.tools.find((t) => t?.id === 'flip')), start: false }],
      },
    ],
    references: ['botsch2004', 'lidmar2003'],
  },
};
