export default {
  id: 'ripples',
  label: 'Ripples along an edge',
  look: 'slanted',
  scene: {
    system: { shape: 'sheet', length: 60, width: 14, noise: 0.005 }, material: { gamma: 2000 }, method: { speed: 15 }, growth: { grow: true, where: 'rim', spot: 0.3, growth_rate: 1, growth_limit: 1.5 }, remeshing: { remesh: true },
    view: { colour: 'height', graph: 'energy', balls: 'none' },
  },
  guide: {
    intro: 'Tear a plastic bag, and the torn edge is rippled. The tear has stretched the material there for good. In this strip the material grows along the rim, with the same effect.',
    sections: [
      {
        title: 'What to do',
        body: ['Press <b>Run</b>. The strip stays flat at first, although it is under pressure along its rim. Then it buckles, and waves run along both edges.'],
        tries: [
          { label: 'Let it grow more', set: { 'growth.growth_limit': 2 } },
          { label: 'A softer strip', set: { 'material.gamma': 300 }, fresh: true },
          { label: 'A strip that is harder to stretch', set: { 'material.gamma': 10000 }, fresh: true },
        ],
      },
      {
        title: 'What to look for',
        list: [
          'The thinner the strip, which means the larger <i>γ</i>, the shorter are the waves.',
          'The energy of stretching drops when the strip buckles. This can be seen in the graph.',
          'At the edges the mesh gets new vertices, because the material there becomes longer.',
        ],
      },
      { title: 'In nature', body: ['Long leaves have ripples along their edges for the same reason. In the experiments of Sharon and co-workers with torn sheets, there are waves on top of waves. For that, one needs a much finer mesh than the one here.'] },
    ],
    references: ['sharon2002', 'liang2009', 'klein2007'],
  },
};
