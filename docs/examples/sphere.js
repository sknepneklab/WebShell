const model = (stretching, bending) => ({ 'material.stretching': stretching, 'material.bending': bending });
export default {
  id: 'sphere',
  label: 'Buckling of a sphere',
  scene: {
    system: { shape: 'sphere', m: 6, n: 0 }, material: { gamma: 3000 }, method: { speed: 2 }, sweep: { from: 10, to: 100000, points: 21 }, view: { colour: 'bending', graph: 'sweep' },
  },
  guide: {
    intro: 'A sphere made of a triangular lattice needs at least twelve vertices with five neighbours, the red ones. A small shell stays round. A large one turns into an icosahedron, with the red vertices at its corners. The shells of viruses do the same.',
    sections: [
      {
        title: 'What to do',
        body: ['Press <b>Run</b>. Then change the Föppl–von Kármán number <i>γ</i> on the Material tab, or here. It says how large and thin the shell is.'],
        tries: [
          { label: 'Small: γ = 50', set: { 'material.gamma': 50 } }, { label: 'At the transition: γ = 200', set: { 'material.gamma': 200 } }, { label: 'Large: γ = 3000', set: { 'material.gamma': 3000 } }, { label: 'Very large: γ = 100 000', set: { 'material.gamma': 1e5 } },
        ],
      },
      {
        title: 'Where does it buckle?',
        body: ['A sweep goes through many values of <i>γ</i> and records the <b>asphericity</b>, which is 0 for a sphere. It rises by a factor of a thousand around <i>γ</i> ≈ 10². The line at 154 is the value at which a single five-fold vertex in a flat sheet buckles.'],
        tries: [{ label: 'Sweep from 10 to 100 000', sweep: true }],
      },
      {
        title: 'Does the model matter?',
        body: ['Choose other models for stretching and bending, and sweep again. The old curves stay in the graph. For closed shells they lie close to each other, because the energy of Gaussian curvature is then only a constant.'],
        tries: [
          { label: 'Continuous sheet, mean curvature', set: model('cauchy_green', 'area_gradient'), sweep: true },
          { label: 'Rubber, Laplacian', set: model('neo_hookean', 'laplacian'), sweep: true },
          { label: 'Back to springs and normals', set: model('springs', 'normals') },
        ],
      },
      {
        title: 'Other shells',
        body: ['The steps <i>m</i> and <i>n</i> from one five-fold vertex to the next give all shells of Caspar and Klug.'],
        tries: [
          { label: '(3, 1): left- or right-handed', set: { 'system.m': 3, 'system.n': 1 } }, { label: '(5, 5)', set: { 'system.m': 5, 'system.n': 5 } }, { label: '(14, 0), with 1962 vertices', set: { 'system.m': 14, 'system.n': 0 } },
        ],
      },
    ],
    references: ['lidmar2003', 'caspar1962', 'siber2006'],
  },
};
