// The tabs of the side panel.

import { EXAMPLES } from '../../examples/index.js';
import { REFERENCES } from '../references.js';
import { BENDING, STRETCHING, icosahedral, kindOfShell, shapeMeasure } from '../scene.js';
import { QUANTITIES } from '../view/colour.js';
import { controls, live, metrics } from './controls.js';
import { download, format, h } from './dom.js';
import { GRAPHS, graphKey, graphName, graphsFor, histogram } from './graphs.js';

const button = (label, onclick, properties = {}) => h('button', { type: 'button', class: 'button', onclick, ...properties }, label);
const link = (href, text) => h('a', { href, target: '_blank', rel: 'noopener' }, text);

export function panels(app) {
  const { slider, select, checkbox, choice, section } = controls(app);
  const help = (html) => h('p', { class: 'help-text', html });
  const status = (compute) => h('div', { class: 'model-status' }, live(app, () => (app.frame ? compute(app.frame.status) : '')));
  const rows = (...children) => h('div', { class: `action-row${children.length === 1 ? ' action-row--single' : ''}` }, ...children);

  // ----------------------------------------------------------------- Shell
  function system(panel) {
    const { system: s } = app.scene, open = kindOfShell(app.scene) !== 'sphere', saved = s.shape === 'saved';
    panel.append(...[
      section('Shape',
        select('system', 'shape', 'Start from', [['sphere', 'A sphere'], ['disc', 'A disc with one defect'], ['sheet', 'A flat sheet'], ...(app.scene.saved ? [['saved', 'The shell from a file']] : [])]),
        s.shape === 'sphere' && [
          slider('system', 'm', '<i>m</i>', { min: 0, max: 20, step: 1, onRelease: true }), slider('system', 'n', '<i>n</i>', { min: 0, max: 20, step: 1, onRelease: true }),
          help(`The sphere of Caspar and Klug. From one vertex with five neighbours to the next it is ${s.m} steps along the lattice and ${s.n} after a turn by 60°. This makes 10(<i>m</i>² + <i>mn</i> + <i>n</i>²) + 2 = ${icosahedral(s.m, s.n)} vertices.`)],
        s.shape === 'disc' && [
          slider('system', 'sectors', 'Neighbours of the vertex in the middle', { min: 4, max: 9, step: 1, onRelease: true, hint: 'Sectors of 60° are taken out of a flat lattice or put in. With six it stays flat.' }),
          slider('system', 'radius', 'Radius, in edges', { min: 3, max: 30, step: 1, onRelease: true }),
          choice('system', 'round', 'Rim', [[true, 'Round'], [false, 'With corners']])],
        s.shape === 'sheet' && [slider('system', 'length', 'Length, in edges', { min: 5, max: 120, step: 1, onRelease: true }), slider('system', 'width', 'Width, in edges', { min: 4, max: 60, step: 1, onRelease: true })]),
      !saved && section('In the beginning',
        select('system', 'rest', 'Shape without stress', [['lattice', 'All edges equally long'], ['built', 'The shape as it is built']]),
        help(s.rest === 'lattice' ? 'Every triangle would like to have equal sides of length 1. On a sphere they cannot all have that, so there is stress around the defects.' : 'There is no stretching in the beginning. The shell remembers this shape.'),
        s.shape === 'sphere' ? slider('system', 'stretch', 'Pull along <i>z</i> by a factor of', { min: 0.4, max: 3, step: 0.05, onRelease: true }) : slider('system', 'bend', 'Bend by', { min: -0.5, max: 0.5, step: 0.01, onRelease: true, hint: 'Height of the middle in units of the size. A shell with more than six neighbours in the middle becomes a saddle.' }),
        slider('system', 'noise', 'Noise', { min: 0, max: 0.2, step: 0.005, onRelease: true, hint: 'Random shift of all vertices. Without it, a perfectly flat sheet cannot know in which direction to buckle.' })),
      section('By hand',
        help('The tools at the right of the picture pull the shell, let it grow at one place, and change its edges. All of them work while it runs.'),
        slider('hand', 'width', 'Width of what they take hold of', { min: 0.5, max: 10, step: 0.1 }),
        slider('hand', 'amount', 'Strength of growing and shrinking', { min: 0.02, max: 0.7, step: 0.01 }),
        rows(button('Shake', () => app.shake(), { title: 'Move all vertices at random (K)' }), button('Undo', () => app.undo(), { title: 'Take back the last change (U)' }),
          open ? button('Bend', () => app.edit('bend', { amount: 0.1 })) : button('Pull along z', () => app.edit('stretch', { factor: 1.3 })),
          open ? button('Bend back', () => app.edit('bend', { amount: -0.1 })) : button('Press along z', () => app.edit('stretch', { factor: 1 / 1.3 })))),
    ].filter(Boolean));
  }

  // -------------------------------------------------------------- Material
  function material(panel) {
    const { material: m } = app.scene, sphere = kindOfShell(app.scene) === 'sphere', curved = ['area_gradient', 'laplacian'].includes(m.bending);
    panel.append(...[
      section('Föppl–von Kármán number',
        slider('material', 'gamma', '<i>γ</i> = <i>Y</i> <i>R</i>² / <i>κ</i>', { min: 1, max: 1e5, log: true, hint: `How hard it is to stretch the shell, compared with bending it. <i>R</i> is ${sphere ? 'the radius of the sphere' : kindOfShell(app.scene) === 'disc' ? 'the radius of the disc' : 'half the width of the sheet'} when it was made. A small, thick shell has a small number, and a large, thin one a large number.` }),
        h('p', { class: 'help-text' }, live(app, () => (app.frame ? `This is a thickness of about R/${format(Math.sqrt(app.scene.material.gamma / 10.7))}, if the shell is made of one material.${Math.abs(app.frame.status.gamma / app.scene.material.gamma - 1) > 1e-3 ? ` After growth, the number is ${format(app.frame.status.gamma)} now.` : ''}` : '')))),
      section('Stretching',
        select('material', 'stretching', 'Model', Object.entries(STRETCHING).map(([key, { label }]) => [key, label])),
        help(STRETCHING[m.stretching].text),
        m.stretching !== 'springs' && slider('material', 'poisson', 'Poisson’s ratio <i>ν</i>', { min: -0.5, max: 0.8, step: 0.01 })),
      section('Bending',
        select('material', 'bending', 'Model', Object.entries(BENDING).map(([key, { label }]) => [key, label])),
        help(BENDING[m.bending].text),
        curved && slider('material', 'curvature', 'Curvature it would like to have, times <i>R</i>', { min: -3, max: 3, step: 0.05, hint: sphere ? 'At 1 a round sphere is not bent at all.' : 'Mean curvature: 1 is a cap of a sphere with the radius <i>R</i>.' })),
      sphere ? section('Volume',
        checkbox('material', 'keep_volume', 'Keep the volume fixed'),
        m.keep_volume && [
          slider('material', 'volume', 'Volume, compared with the one at the start', { min: 0.2, max: 1.5, step: 0.01 }),
          slider('material', 'volume_rate', 'Change in 100 steps, in %', { min: 0.1, max: 20, log: true })],
        status((s) => `The volume is ${format(s.volume)} now.`))
        : section('Rim', checkbox('material', 'rim_held', 'Hold the rim where it is')),
    ]);
  }

  // ---------------------------------------------------------------- Method
  function method(panel) {
    const { method: m } = app.scene, fire = m.name === 'fire', { name } = shapeMeasure(app.scene);
    panel.append(
      section('Method',
        select('method', 'name', 'How to move', [['fire', 'To the next minimum (FIRE)'], ['brownian', 'Brownian motion']]),
        help(fire ? 'Slides downhill in the energy, and faster as long as it goes down.' : 'Every vertex follows its force and is kicked at random, like a shell in warm water.'),
        !fire && slider('method', 'temperature', 'Temperature <i>kT</i> / <i>κ</i>', { min: 0.0001, max: 10, log: true, hint: 'Red blood cells have about 0.02 and lipid vesicles 0.05.' }),
        fire && slider('method', 'tolerance', 'At rest when no vertex would move more than', { min: 1e-9, max: 1e-3, log: true, hint: 'In units of an edge. Smaller values take longer, and matter close to a transition.' }),
        slider('method', 'speed', 'Steps per frame', { min: 1, max: 500, log: true, hint: 'How fast it runs on screen. A frame never takes much longer than 40 ms.' }),
        slider('method', 'step', 'Length of a step', { min: 0.05, max: 1.2, step: 0.05, hint: 'In units of the inverse of the fastest vibration. Make it smaller if a shell does not settle.' })),
      section('Now', status((s) => (app.sweeping ? `Sweep: ${app.frame.sweep.rows.length} of ${app.frame.sweep.of} points are done.` : app.running ? 'Running …' : s.message || 'Press Run to start.'))),
      section('Sweep',
        help(`Lets the shell come to rest at one <i>γ</i> after the other, and records its ${name} and its energy. Change the model and sweep again, and both are in one graph.`),
        slider('sweep', 'from', 'From <i>γ</i>', { min: 1, max: 1e6, log: true }),
        slider('sweep', 'to', 'To <i>γ</i>', { min: 1, max: 1e6, log: true }),
        slider('sweep', 'points', 'Points', { min: 3, max: 60, step: 1 }),
        rows(button('Start the sweep', () => app.sweep()), button('Save the table', () => app.try(() => app.saveSweeps())))));
  }

  // ------------------------------------------------------- Growth and mesh
  function growth(panel) {
    const { growth: g, remeshing: r } = app.scene, open = kindOfShell(app.scene) !== 'sphere';
    panel.append(
      section('Growth',
        checkbox('growth', 'grow', 'Let the shell grow'),
        g.grow && [
          select('growth', 'where', 'Where', [['everywhere', 'Everywhere'], ['centre', open ? 'In the middle' : 'At the top'], ...(open ? [['rim', 'At the rim']] : [])]),
          g.where !== 'everywhere' && slider('growth', 'spot', 'Width of the part that grows', { min: 0.05, max: 1, step: 0.01, hint: 'In units of the size.' }),
          slider('growth', 'growth_rate', 'Lengths grow in 100 steps by, in %', { min: 0.05, max: 10, log: true }),
          slider('growth', 'growth_limit', 'Until they have grown by a factor of', { min: 1, max: 6, step: 0.1 })],
        help('Growth changes the shape that every triangle would like to have, its reference metric. If the triangles then no longer fit together in a plane, the shell has to bend or stretch.'),
        status((s) => `Lengths have grown by up to ${format(s.grown)}, and the area at rest is ${format(s.rest_area)}.`)),
      section('Remeshing while it runs',
        checkbox('remeshing', 'remesh', 'Keep the triangles in good shape'),
        r.remesh && [
          slider('remeshing', 'edge', 'Wanted length of an edge', { min: 0.3, max: 3, step: 0.05 }),
          slider('remeshing', 'longest', 'Split edges longer than', { min: 1.25, max: 3, step: 0.05, hint: 'Both limits are in units of the wanted length.' }),
          slider('remeshing', 'shortest', 'Remove edges shorter than', { min: 0.2, max: 0.75, step: 0.05 }),
          slider('remeshing', 'remesh_every', 'Look at the mesh every … steps', { min: 5, max: 1000, log: true })],
        help('Long edges are split, short ones removed, and others flipped where that makes the angles more even. The shape that the shell would like to have is carried over to the new triangles.')),
      section('Change the mesh now',
        rows(button('Refine everything', () => app.edit('refine'), { title: 'Every triangle becomes three, and the edges are flipped' }), button('Remesh once', () => app.edit('remesh')),
          button('Split long edges', () => app.edit('splitLong')), button('Remove short edges', () => app.edit('collapseShort')), button('Even out the angles', () => app.edit('equalise')), button('Undo', () => app.undo())),
        status((s) => `${s.vertices} vertices. Edges from ${format(s.shortest)} to ${format(s.longest)}, ${format(s.edge)} on average. The worst triangle has the quality ${format(s.quality, 2)}.`)));
  }

  // --------------------------------------------------------------- Display
  function display(panel) {
    const { view } = app.scene, percent = { min: 0, max: 1, step: 0.01 }, scaled = QUANTITIES[view.colour] && !QUANTITIES[view.colour].kinds;
    const hold = h('input', { type: 'checkbox', onchange: () => app.hold(hold.checked) });
    hold.checked = app.viewer.scale.held;
    const from = (name, label) => button(label, () => app.viewer.lookFrom(name));
    panel.append(
      section('Shell',
        select('view', 'colour', 'Colour by', [['plain', 'Plain'], ...Object.entries(QUANTITIES).map(([key, q]) => [key, q.label])]),
        scaled && h('label', { class: 'checkbox' }, hold, 'Keep the present colour range'),
        scaled && QUANTITIES[view.colour].centre === undefined && select('view', 'map', 'Colours for amounts', [['viridis', 'Viridis'], ['blues', 'Blues']]),
        choice('view', 'shading', 'Light', [['smooth', 'Smooth'], ['facets', 'Flat triangles']]),
        slider('view', 'surface', 'Opacity', { ...percent, hint: 'Below 1 the far side shines through.' })),
      section('Mesh',
        checkbox('view', 'mesh', 'Edges'),
        select('view', 'balls', 'Balls on', [['defects', 'Vertices without six neighbours'], ['all', 'All vertices'], ['none', 'None']]),
        slider('view', 'size', 'Size of the balls', { min: 0.2, max: 2.5, step: 0.05 }),
        select('view', 'labels', 'Labels', [['none', 'None'], ['index', 'Numbers of the vertices'], ['neighbours', 'Numbers of neighbours']])),
      section('View',
        h('div', { class: 'control' }, h('div', { class: 'control__label' }, 'Look from'), rows(from('top', 'The top'), from('front', 'The front'), from('side', 'The side'), from('slanted', 'Above and aside'))),
        checkbox('view', 'spin', 'Turn slowly'),
        checkbox('view', 'perspective', 'Perspective'),
        slider('view', 'fog', 'Fade with distance', percent),
        select('view', 'background', 'Background', [['paper', 'Paper'], ['white', 'White'], ['black', 'Black']])),
      section('Graph on the picture', select('view', 'graph', 'Show', [['none', 'None'], ...Object.entries(GRAPHS).filter(([key, g]) => !g.needs || g.needs(app.scene) || key === view.graph).map(([key, g]) => [key, graphName(g, app.scene)])])));
  }

  // -------------------------------------------------------------- Analysis
  function analysis(panel) {
    const now = (read) => () => (app.frame ? read(app.frame.status) : NaN), shape = shapeMeasure(app.scene), sphere = kindOfShell(app.scene) === 'sphere';
    panel.append(
      h('section', { class: 'panel-section' }, h('h2', {}, 'Energy, in units of κ'), metrics(app, [
        ['Total', now((s) => format(s.energy, 6))], ['Stretching', now((s) => format(s.stretching, 5))], ['Bending', now((s) => format(s.bending, 5))],
      ])),
      h('section', { class: 'panel-section' }, h('h2', {}, 'Shape'), metrics(app, [
        ['<i>γ</i> now', now((s) => s.gamma)], [shape.label, now((s) => s[shape.key])], ['Mean distance from the middle', now((s) => s.radius)],
        ['Area', now((s) => s.area)], ['Area at rest', now((s) => s.rest_area)], ...(sphere ? [['Volume, compared with the start', now((s) => s.volume)]] : []),
      ]), help(shape.text)),
      h('section', { class: 'panel-section' }, h('h2', {}, 'Mesh'), metrics(app, [
        ['Vertices, edges, triangles', now((s) => `${s.vertices}, ${s.edges}, ${s.faces}`)],
        ...['3 or fewer', '4', '5', '6', '7', '8', '9 or more'].map((name, k) => [`With ${name} neighbours`, now((s) => String(s.counts[k]))]),
        ...(sphere ? [] : [['At the rim', now((s) => String(s.rim))]]),
        ['Total charge', now((s) => String(s.charge))], ['Split, removed, flipped', now((s) => `${s.splits}, ${s.collapses}, ${s.flips}`)], ['Quality of the worst triangle', now((s) => s.quality)],
      ]), help(sphere ? 'The charge is Σ(6 − <i>z</i>) over all vertices with <i>z</i> neighbours. On a sphere it is always 12, whatever happens to the mesh. This follows from Euler’s formula.' : 'The charge is Σ(6 − <i>z</i>) over the vertices inside, plus Σ(4 − <i>z</i>) along the rim. For a sheet without holes it is always 6.')));

    // Filled at once, because no new frame comes while the run is paused
    const show = (element, refresh) => {
      app.shownGraphs.add({ element, refresh });
      refresh();
    };
    const bars = histogram(app), quantity = QUANTITIES[app.scene.view.colour];
    panel.append(h('section', { class: 'panel-section' }, h('h2', {}, `Distribution: ${(quantity?.label ?? 'nothing chosen').toLowerCase()}`), quantity ? bars.element : help('Colour the shell by a quantity on the Display tab to see how it is distributed.')));
    if (quantity) show(bars.element, () => bars.fill());
    for (const [, spec] of graphsFor(app.scene)) {
      const graph = spec.make(app.scene);
      panel.append(h('section', { class: 'panel-section' }, h('h2', {}, graphName(spec, app.scene)), graph.element, ...[graphKey(spec)].filter(Boolean)));
      show(graph.element, () => spec.fill(graph, app));
    }
  }

  // ---------------------------------------------------------------- Export
  function exporting(panel) {
    const message = h('p', { class: 'help-text', role: 'status' });
    const attempt = async (action) => {
      message.textContent = '';
      try { await action(); } catch (error) { message.textContent = `Not done. ${error instanceof SyntaxError ? 'This file is not valid JSON.' : error.message}`; }
    };
    const input = h('input', {
      type: 'file', accept: 'application/json,.json', hidden: true,
      onchange: () => attempt(async () => {
        const file = input.files[0];
        input.value = '';
        if (file) await app.loadScene(JSON.parse(await file.text()));
      }),
    });
    const group = (title, about, ...children) => h('section', { class: 'panel-section' }, h('h2', {}, title), h('p', { class: 'panel-section__desc' }, about), h('div', { class: `action-row${children.length === 1 ? ' action-row--single' : ''}` }, ...children));
    panel.append(
      group('Picture', 'What is on screen, as a PNG file. The large one has three times as many pixels in each direction, for print.', button('Save picture', () => app.savePicture()), button('Large picture', () => app.savePicture(3))),
      group('Tables', 'In CSV format: all vertices with their curvature, strain and energies, the triangles, the course of the run, and the sweeps.',
        button('Vertices', () => attempt(() => app.saveVertices())), button('Triangles', () => app.saveTriangles()), button('Course of the run', () => app.saveHistory()), button('Sweeps', () => attempt(() => app.saveSweeps()))),
      message, input,
      group('For ActiveShells', 'The mesh with its reference metric, and a Python script that relaxes it with the same material in ActiveShells itself. Put both files in one folder.',
        button('Mesh (JSON)', () => attempt(() => app.saveMesh())), button('Script (Python)', () => attempt(() => app.saveScript()))),
      group('For other programs', 'The surface as a Wavefront OBJ file, which Blender, ParaView and MeshLab can read.', button('Surface (OBJ)', () => attempt(() => app.saveObj()))),
      group('Everything', 'All settings and the shell as it is now, as a JSON file that this page can load again. Nothing is stored on a server.',
        button('Save everything', () => attempt(async () => download(app.fileName('scene', 'json'), JSON.stringify(await app.present()), 'application/json'))), button('Load', () => input.click())));
  }

  // ----------------------------------------------------------------- Guide
  const rich = (tag, html, properties = {}) => h(tag, { ...properties, html });

  function guide(panel) {
    const example = EXAMPLES.find((e) => e.id === app.scene.id);
    if (example) {
      const { intro, sections, references = [] } = example.guide;
      panel.append(h('section', { class: 'panel-section guide' },
        h('h2', {}, example.label), rich('p', intro),
        ...sections.flatMap((s) => [
          h('h3', {}, s.title),
          ...(s.body ?? []).map((text) => rich('p', text)),
          s.tries && h('div', { class: 'tries' }, ...s.tries.map((t) => button(t.label, () => app.attempt(t)))),
          s.list && h('ul', {}, ...s.list.map((text) => rich('li', text))),
        ].filter(Boolean))));
      if (references.length) panel.append(sources('Further reading', references));
    }
    panel.append(h('section', { class: 'panel-section guide' },
      h('h2', {}, 'With the mouse'),
      h('ul', {}, ...[
        '<b>Drag</b> to turn the picture, <b>wheel</b> or right button to zoom, <b>Shift + drag</b> to move it.',
        '<b>Click</b> selects a vertex and shows its numbers.',
        'The tools at the right <b>pull</b> the shell, make it <b>grow</b> or <b>shrink</b> at one place, and <b>flip</b>, <b>split</b> or <b>collapse</b> an edge.',
      ].map((text) => rich('li', text))),
      rich('p', 'All of this works while the shell moves. Once it is at rest, any change sets it in motion again. Keys: space runs or pauses, K shakes the shell, U takes back the last change, 0 shows everything.'),
      h('h2', { style: 'margin-top: 18px' }, 'The model'),
      rich('p', 'A shell is a surface made of triangles. It costs energy to <b>stretch</b> it, with Young’s modulus <i>Y</i>, and to <b>bend</b> it, with the rigidity <i>κ</i>. There is no other physics here: no flow, no chemistry and no activity.'),
      rich('p', '<i>γ</i> = <i>Y</i> <i>R</i>² / <i>κ</i>', { class: 'equation' }),
      rich('p', 'Only this one number matters for the shape, the <b>Föppl–von Kármán number</b>. Bending does not depend on size, but the energy of stretching grows with the area. So a large shell rather bends than stretches: it buckles.'),
      rich('p', 'Each triangle remembers the shape that it would like to have, its <b>reference metric</b>. Growth changes it, and remeshing carries it over to new triangles.'),
      h('h3', {}, 'Units and colours'),
      rich('p', 'Energies are in units of <i>κ</i> and lengths in units of <i>a</i>, the edge of the lattice. Balls mark vertices without six neighbours: <b>five</b> are red, <b>seven</b> yellow, <b>four</b> green and <b>eight</b> purple.')));
    panel.append(sources('About the model', ['seung1988', 'lidmar2003', 'efrati2009']));
  }

  function sources(title, keys) {
    return h('section', { class: 'panel-section' }, h('h2', {}, title), h('ul', { class: 'sources' },
      ...keys.map((key) => { const [text, doi] = REFERENCES[key];  return h('li', {}, `${text}. `, doi && link(`https://doi.org/${doi}`, `doi:${doi}`)); })));
  }

  // --------------------------------------------------------------- Credits
  function credits(panel) {
    panel.append(h('section', { class: 'panel-section guide' }, h('h2', {}, 'This page'),
      h('p', {}, h('b', {}, 'Rastko Sknepnek'), h('br'), 'University of Dundee'),
      h('p', {}, 'The page runs in your browser and sends nothing to a server. Its look is that of Vertex Model Explorer, SAMoS Explorer and Thomson Explorer.')),
    h('section', { class: 'panel-section guide' }, h('h2', {}, 'ActiveShells'),
      h('p', {}, 'The mesh, the forces, the reference metric, FIRE and the remeshing are the C++ code of ', h('b', {}, 'ActiveShells'), ' by Rastko Sknepnek and Euan Mackay, compiled to WebAssembly. It is under the MIT licence.'),
      h('p', {}, 'ActiveShells can do much more: viscoelastic and active stresses, chemistry on the surface, and flow in the fluid around it. For all of this, and for large shells and long runs, use ActiveShells itself. The Export tab writes a mesh and a script for it.'),
      h('p', {}, 'A few of its formulas were corrected for this page, mostly at the rim of open shells. The list is in the file ', h('b', {}, 'notes/activeshells-corrections.md'), '.')),
    sources('Models and methods', ['caspar1962', 'seung1988', 'schmidt2012', 'helfrich1973', 'gompper1996', 'bitzek2006', 'botsch2004']));
  }

  return [
    { id: 'guide', label: 'Guide', icon: 'notes', render: guide },
    { id: 'system', label: 'Shell', icon: 'shell', render: system },
    { id: 'material', label: 'Material', icon: 'material', render: material },
    { id: 'method', label: 'Method and sweeps', icon: 'parameters', render: method },
    { id: 'growth', label: 'Growth and mesh', icon: 'growth', render: growth },
    { id: 'display', label: 'Display', icon: 'visualisation', render: display },
    { id: 'analysis', label: 'Analysis', icon: 'analysis', render: analysis },
    { id: 'export', label: 'Export', icon: 'export', render: exporting },
    { id: 'credits', label: 'Credits', icon: 'credits', render: credits },
  ];
}
