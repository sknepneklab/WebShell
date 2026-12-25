export default {
  id: 'fivefold',
  label: 'Five-fold defect: a cone',
  scene: {
    system: { shape: 'disc', sectors: 5, radius: 12, round: true, bend: 0.02, noise: 0.01 }, material: { gamma: 1000 }, method: { tolerance: 1e-7 },
    sweep: { from: 60, to: 400, points: 18 }, view: { colour: 'strain', graph: 'sweep' },
  },
  guide: {
    intro: 'Cut a sector of 60° out of a triangular lattice and glue the edges together. The vertex in the middle now has five neighbours. In the plane, the rim is stretched and the middle is squeezed. If the disc is large enough, it is cheaper to bend into a cone.',
    sections: [
      {
        title: 'What to do',
        body: ['Press <b>Run</b>. The colours show how much the area has changed: red is stretched, blue is squeezed. Then make the disc softer to bend or harder.'],
        tries: [{ label: 'Flat: γ = 80', set: { 'material.gamma': 80 } }, { label: 'Just a cone: γ = 150', set: { 'material.gamma': 150 } }, { label: 'A sharp cone: γ = 5000', set: { 'material.gamma': 5000 } }],
      },
      {
        title: 'The transition',
        body: [
          'The sweep shows the height of the disc. It is zero up to a certain <i>γ</i>, and then grows like a square root.',
          'Seung and Nelson found the value 154, for large discs that keep their five corners and are measured to them. This is the line in the graph. A round disc of the same radius has more material far from the middle, so it buckles earlier, and so does a small one: here at about 115 for the round disc, 126 for the one with corners, and 132 for the larger one, which takes a while.',
        ],
        tries: [
          { label: 'Sweep a round disc', set: { 'system.round': true, 'system.radius': 12 }, sweep: true },
          { label: 'Sweep one with corners', set: { 'system.round': false, 'system.radius': 12 }, sweep: true },
          { label: 'Sweep a larger one with corners', set: { 'system.round': false, 'system.radius': 24 }, sweep: true },
        ],
      },
      {
        title: 'The model of bending matters here',
        body: [
          'The angles between triangles contain a rigidity for Gaussian curvature. For a closed shell this only adds a constant, but a sheet with a rim feels it. The other two models have no such term, and with them the disc buckles later.',
        ],
        tries: [{ label: 'Sweep with mean curvature', set: { 'material.bending': 'area_gradient' }, sweep: true }, { label: 'Sweep with angles', set: { 'material.bending': 'normals' }, sweep: true }],
      },
    ],
    references: ['seung1988', 'schmidt2012'],
  },
};
