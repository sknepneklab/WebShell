export default {
  id: 'deflation',
  label: 'Deflation of a ball',
  scene: {
    system: { shape: 'sphere', m: 8, n: 0, rest: 'built', noise: 0.003 }, material: { gamma: 3000, keep_volume: true, volume: 0.7, volume_rate: 3 }, method: { speed: 5 }, view: { colour: 'bending', balls: 'none', graph: 'energy' },
  },
  guide: {
    intro: 'This sphere has no stress in the beginning, because it remembers the shape in which it was built. Now its volume slowly shrinks, as if air was let out of a ball.',
    sections: [
      {
        title: 'What to do',
        body: ['Press <b>Run</b>. At first the ball only shrinks evenly, and the energy of stretching rises. Then dimples appear, and the energy of stretching falls: bending a narrow ring is cheaper than squeezing the whole ball.'],
        tries: [{ label: 'Let out a little: 90%', set: { 'material.volume': 0.9 } }, { label: 'Let out more: 50%', set: { 'material.volume': 0.5 } }, { label: 'Blow it up again', set: { 'material.volume': 1 } }],
      },
      {
        title: 'Thick and thin',
        body: ['A thick ball can lose more volume before it buckles. With <i>γ</i> = 500 it is still round at 90%.'],
        tries: [
          { label: 'Thick: γ = 500', set: { 'material.gamma': 500, 'material.volume': 0.7 }, fresh: true },
          { label: 'Thin: γ = 10 000', set: { 'material.gamma': 10000, 'material.volume': 0.7 }, fresh: true },
        ],
      },
      { title: 'Good to know', body: ['The sides of a dimple can pass through each other here, because nothing keeps them apart. So do not let out too much.'] },
    ],
    references: ['knoche2011', 'vliegenthart2011'],
  },
};
