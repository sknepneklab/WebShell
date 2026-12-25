const disc = (set) => ({ 'system.shape': 'disc', 'system.sectors': 6, ...set });
export default {
  id: 'leaf',
  label: 'A leaf with a growing rim',
  scene: {
    system: { shape: 'disc', sectors: 6, radius: 12, noise: 0.005 }, material: { gamma: 1000 }, method: { speed: 15 }, growth: { grow: true, where: 'rim', spot: 0.25, growth_rate: 1, growth_limit: 1.6 }, remeshing: { remesh: true },
    view: { colour: 'growth', graph: 'shape', balls: 'none' },
  },
  guide: {
    intro: 'A flat disc has no reason to bend. But if its rim grows more than its middle, the rim gets too long for a plane. The leaf makes waves, as lettuce does.',
    sections: [
      {
        title: 'What to do',
        body: ['Press <b>Run</b>. The colours show how much the material has grown. The leaf stays flat until its rim has grown by more than a tenth. Then it becomes a saddle, or it makes three waves. Which one it is depends on the small bumps in the beginning. A thinner leaf bends more easily, so it can have more of them.'],
        tries: [
          { label: 'Let the rim grow twofold', set: disc({ 'growth.where': 'rim', 'growth.growth_limit': 2, 'material.gamma': 1000 }) },
          { label: 'A much thinner leaf', set: disc({ 'growth.where': 'rim', 'growth.growth_limit': 2, 'material.gamma': 10000 }) },
          { label: 'Colour: Gaussian curvature', set: { 'view.colour': 'gauss' }, start: false },
        ],
      },
      {
        title: 'The other way round',
        body: ['If the middle grows more than the rim, the leaf becomes a dome. The Gaussian curvature is positive then.'],
        tries: [{ label: 'Let the middle grow', set: disc({ 'growth.where': 'centre', 'growth.spot': 0.4, 'growth.growth_limit': 1.5, 'material.gamma': 1000 }) }],
      },
      {
        title: 'Grow it by hand',
        body: ['With the growing tool you decide where the material grows. Paint on the leaf, and it finds its new shape.'],
        tries: [{ label: 'A flat leaf and the tool', set: disc({ 'growth.grow': false, 'material.gamma': 1000 }), run: (app) => { app.useTool(app.tools.find((t) => t?.id === 'grow')); } }],
      },
    ],
    references: ['dervaux2008', 'liang2009', 'klein2007', 'efrati2009'],
  },
};
