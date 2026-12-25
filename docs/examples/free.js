export default {
  id: 'free',
  label: 'Free exploration',
  scene: { system: { shape: 'sphere', m: 4, n: 2 }, material: { gamma: 400 } },
  guide: {
    intro: 'Start from any shape and set everything yourself. The tabs at the left go from the shape to the material, the method and growth.',
    sections: [
      {
        title: 'Some shells to start from',
        tries: [
          { label: 'A sphere without mirror planes', set: { 'system.shape': 'sphere', 'system.m': 5, 'system.n': 3, 'material.gamma': 2000 } },
          { label: 'A disc with a four-fold defect', set: { 'system.shape': 'disc', 'system.sectors': 4, 'system.radius': 12, 'system.bend': 0.2, 'material.gamma': 1000 } },
          { label: 'A disc with nine sectors', set: { 'system.shape': 'disc', 'system.sectors': 9, 'system.radius': 12, 'system.bend': 0.1, 'material.gamma': 1000 } },
          { label: 'A sheet that wants to curl', set: { 'system.shape': 'sheet', 'system.length': 40, 'system.width': 14, 'system.bend': 0.05, 'material.gamma': 200, 'material.bending': 'area_gradient', 'material.curvature': 1.5 } },
        ],
      },
      { title: 'A warm shell', body: ['With Brownian motion, heat makes the shell shake and wrinkle.'], tries: [{ label: 'Heat it', set: { 'method.name': 'brownian', 'method.temperature': 0.1, 'method.speed': 20 } }, { label: 'Cool it down', set: { 'method.name': 'fire', 'method.speed': 5 } }] },
    ],
  },
};
