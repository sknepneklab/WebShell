export default {
  id: 'growing',
  label: 'A shell that grows',
  scene: {
    system: { shape: 'sphere', m: 3, n: 0 }, material: { gamma: 60 }, method: { speed: 10 }, growth: { grow: true, where: 'everywhere', growth_rate: 2, growth_limit: 5 }, remeshing: { remesh: true }, view: { colour: 'bending', graph: 'path' },
  },
  guide: {
    intro: 'This shell takes up new material everywhere, and gets five times as large. Its rigidity stays the same, so the Föppl–von Kármán number grows with the area: from 60 to 1500. On its way the shell buckles.',
    sections: [
      {
        title: 'What to do',
        body: ['Press <b>Run</b>. The graph shows the asphericity against the present <i>γ</i>. It follows the same curve as the sweep in the first example, only that here it is one shell that grows.'],
        tries: [{ label: 'Grow slowly', set: { 'growth.growth_rate': 0.7 }, fresh: true }, { label: 'Grow fast', set: { 'growth.growth_rate': 6 }, fresh: true }],
      },
      {
        title: 'Where the new vertices come from',
        body: ['Growing makes the edges longer. When they are too long, the whole mesh is refined, so the triangles always have about the same size. The twelve five-fold vertices stay where they are.'],
        tries: [{ label: 'Grow without remeshing', set: { 'remeshing.remesh': false }, fresh: true }, { label: 'With remeshing again', set: { 'remeshing.remesh': true }, fresh: true }],
      },
      {
        title: 'Only one side',
        body: ['If just the region around the top grows, the shell gets a bump.'],
        tries: [{ label: 'Grow at the top', set: { 'growth.where': 'centre', 'growth.spot': 0.6, 'growth.growth_limit': 3, 'material.gamma': 300 }, fresh: true }],
      },
    ],
    references: ['lidmar2003', 'dervaux2008'],
  },
};
