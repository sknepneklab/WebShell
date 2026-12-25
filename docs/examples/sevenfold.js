export default {
  id: 'sevenfold',
  label: 'Seven-fold defect: a saddle',
  scene: {
    system: { shape: 'disc', sectors: 7, radius: 12, round: true, bend: 0.02, noise: 0.01 }, material: { gamma: 1000 }, method: { tolerance: 1e-7 },
    sweep: { from: 80, to: 450, points: 18 }, view: { colour: 'gauss', graph: 'sweep' },
  },
  guide: {
    intro: 'Now put in a sector of 60° instead of taking one out. There is too much material around the middle, and the disc turns into a saddle.',
    sections: [
      {
        title: 'What to do',
        body: ['Press <b>Run</b>. The colours show the Gaussian curvature. It is negative, blue, where the shell is a saddle.'],
        tries: [{ label: 'Flat: γ = 100', set: { 'material.gamma': 100 } }, { label: 'Just a saddle: γ = 200', set: { 'material.gamma': 200 } }, { label: 'A deep saddle: γ = 5000', set: { 'material.gamma': 5000 } }],
      },
      {
        title: 'The transition',
        body: ['A seven-fold defect needs a larger disc to buckle than a five-fold one. For large discs with corners the value is 192.'],
        tries: [{ label: 'Sweep a round disc', set: { 'system.round': true }, sweep: true }, { label: 'Sweep one with corners', set: { 'system.round': false }, sweep: true }],
      },
      {
        title: 'A saddle that costs nothing to bend',
        body: ['The other two models of bending only count the mean curvature. A saddle can have none, like a soap film. So with them this disc is a saddle for every <i>γ</i>, and nearly all of its energy is stretching.'],
        tries: [{ label: 'Mean curvature at γ = 100', set: { 'material.bending': 'area_gradient', 'material.gamma': 100 } }, { label: 'Angles at γ = 100', set: { 'material.bending': 'normals', 'material.gamma': 100 } }],
      },
      {
        title: 'More sectors',
        body: ['With eight or nine sectors there is much more material than fits into a plane.'],
        tries: [{ label: 'Eight sectors', set: { 'system.sectors': 8, 'material.gamma': 1000 } }, { label: 'Nine sectors', set: { 'system.sectors': 9, 'material.gamma': 1000 } }, { label: 'Back to seven', set: { 'system.sectors': 7 } }],
      },
    ],
    references: ['seung1988', 'efrati2009'],
  },
};
