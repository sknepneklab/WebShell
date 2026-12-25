// The tools, in the order of the toolbar. To add one, write an object like those below and list it here.
//
// A tool is an object with
//   id, icon, label, key         how it appears in the toolbar, and its key on the keyboard
//   help                         what to do with it, shown while it is in use
//   moves                        optional; what dragging does: 'turn' or 'move'. Without it, dragging turns the picture
//   click(p)                     the pointer went down and up in one place
//   start(p), drag(p), end(p)    optional; start returns true if the tool takes the drag, otherwise the picture moves
//   cancel()                     optional; returns true if there was something to give up
//   busy()                       optional; true while the tool holds the shell, so that the view stays as it is
//   paint(ink, viewer)           optional; draws on the picture
// p has the place on screen (sx, sy), the vertex and the edge under the pointer (-1 and null if there are none), and the
// keys shift, ctrl, alt, meta.

const look = (app) => ({
  id: 'look', icon: 'look', label: 'Select and look around', key: 'v',
  click: (p) => app.select(p.vertex === app.chosen ? -1 : p.vertex),
});

const drags = (id, icon, label, key, moves, help) => (app) => ({ id, icon, label, key, moves, help, click: (p) => app.select(p.vertex) });

/** A circle as large as the part of the shell that a tool takes hold of */
const spot = (app, ink, viewer, vertex) => {
  const at = vertex >= 0 && vertex < viewer.N && viewer.place(vertex);
  if (!at) return;
  const [, , , s] = viewer.camera.toScreen(...viewer.point(vertex));
  ink.strokeStyle = viewer.theme.ember(1);
  ink.lineWidth = 2;
  ink.setLineDash([4, 3]);
  ink.beginPath();
  ink.arc(at.x, at.y, Math.max(6, app.scene.hand.width * s), 0, 2 * Math.PI);
  ink.stroke();
};

/** Drag a vertex. Its surroundings come along, and the rest of the shell follows while it runs. */
function pull(app) {
  let from = null, first = false;
  const stop = () => {
    const busy = from !== null;
    from = null;
    if (busy && !first) app.letGo();
    return busy;
  };
  return {
    id: 'pull', icon: 'pull', label: 'Pull the shell', key: 'g', help: 'Drag a vertex of the shell and let go. The circle shows what comes along; its width is set on the Shell tab.',
    click: (p) => app.select(p.vertex),
    start(p) {
      if (p.vertex < 0) return false;
      from = { vertex: p.vertex, at: app.viewer.point(p.vertex) };
      first = true;
      return true;
    },
    drag(p) {
      if (!from) return;
      app.drag('pull', { vertex: first ? from.vertex : -1, to: app.viewer.carry(from.at, p.sx, p.sy), width: app.scene.hand.width }, first);
      first = false;
    },
    end: stop, cancel: stop, busy: () => from !== null,
    paint(ink, viewer) { if (!from && viewer.pointer) spot(app, ink, viewer, viewer.pointer.vertex); },
  };
}

/** A brush that makes the material grow or shrink */
const brush = (id, icon, label, key, sign, help) => (app) => {
  let first = false, last = 0;
  const amount = (part) => sign * part * app.scene.hand.amount;
  return {
    id, icon, label, key, help,
    click(p) { if (p.vertex >= 0) app.edit('swell', { vertex: p.vertex, width: app.scene.hand.width, amount: amount(1) }); },
    start(p) {
      first = true;
      last = 0;
      return p.vertex >= 0;
    },
    drag(p) {
      if (p.vertex < 0 || performance.now() - last < 50) return;
      last = performance.now();
      app.drag('swell', { vertex: p.vertex, width: app.scene.hand.width, amount: amount(0.25) }, first);
      first = false;
    },
    end() {},
    paint(ink, viewer) { if (viewer.pointer) spot(app, ink, viewer, viewer.pointer.vertex); },
  };
};

/** Click an edge to change it. */
const edge = (id, icon, label, key, help) => (app) => ({
  id, icon, label, key, help,
  click: (p) => { if (p.edge) app.edit(id, { edge: p.edge }); },
  paint(ink, viewer) {
    const under = viewer.pointer?.edge;
    if (!under || under.some((i) => i >= viewer.N)) return;
    const [a, b] = under.map((i) => viewer.camera.toScreen(...viewer.point(i)));
    ink.strokeStyle = viewer.theme.ember(1);
    ink.lineWidth = 3.5;
    ink.lineCap = 'round';
    ink.beginPath();
    ink.moveTo(a[0], a[1]);
    ink.lineTo(b[0], b[1]);
    ink.stroke();
  },
});

const all = [
  look, pull, null,
  brush('grow', 'grow', 'Let it grow here', 'b', 1, 'Click or paint on the shell, and the material grows there. Width and strength are set on the Shell tab.'),
  brush('shrink', 'shrink', 'Let it shrink here', 'n', -1, 'Click or paint on the shell, and the material shrinks there. Width and strength are set on the Shell tab.'), null,
  edge('flip', 'flip', 'Flip an edge', 'f', 'Click an edge. It then joins the two corners opposite to it, so two vertices lose a neighbour and two gain one.'),
  edge('split', 'split', 'Split an edge', 's', 'Click an edge to put a new vertex in its middle.'),
  edge('collapse', 'merge', 'Collapse an edge', 'x', 'Click an edge to merge its two ends into one vertex.'), null,
  drags('turn', 'turn', 'Turn the picture', 'r', 'turn', 'Drag to turn the picture. Shift moves it instead, and the right button zooms.'),
  drags('move', 'move', 'Move the picture', 'p', 'move', 'Drag to move the picture. The right button zooms.'),
];
export const makeTools = (app) => all.map((make) => make && make(app));
