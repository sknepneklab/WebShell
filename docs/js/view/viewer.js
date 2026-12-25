// The picture: two canvases on top of each other, and the pointer.
//
// WebGL draws everything that has a place in space. A 2D canvas above it holds labels, the selection and whatever the
// current tool wants to show. Much of this is copied from WebThomson.

import { closed } from '../scene.js';
import { Camera, VIEWS } from './camera.js';
import { ColourScale, QUANTITIES, defectColours, kindOf, pack } from './colour.js';
import { Painter } from './gl.js';

const MOST_LABELS = 3000;
const TOOLBAR = 46;                 // pixels at the right that the tools cover
const TURN = 2 * Math.PI;

export class Viewer {
  constructor(stage, app) {
    this.stage = stage;
    this.app = app;
    this.base = stage.querySelector('#shellCanvas');
    this.over = stage.querySelector('#overlayCanvas');
    this.ink = this.over.getContext('2d');
    this.painter = new Painter(this.base);
    this.camera = new Camera();
    this.scale = new ColourScale();
    this.balls = { ball: new Float32Array(0), colour: new Uint32Array(0), n: 0 };
    this.lines = { n: 0 };
    this.N = 0;
    this.pointer = null;
    this.fresh = false;
    this.stale = true;                                 // colours and lines have to be found again
    this.fps = NaN;
    this.painter.onrestore = () => this.recolour();
    this.readTheme();
    new ResizeObserver(() => this.#resize()).observe(stage);
    this.#listen();
  }

  // ------------------------------------------------------------ appearance

  readTheme() {
    const probe = document.createElement('canvas').getContext('2d', { willReadFrequently: true });
    const css = getComputedStyle(document.documentElement);
    const read = (name) => {
      probe.fillStyle = '#000';
      probe.fillStyle = css.getPropertyValue(name).trim();
      probe.fillRect(0, 0, 1, 1);
      return [...probe.getImageData(0, 0, 1, 1).data].slice(0, 3);
    };
    const { background } = this.app.scene.view, text = (rgb, a = 1) => `rgba(${rgb.join(', ')}, ${a})`;
    let [paper, ink] = ['--paper', '--fg-1'].map(read);
    const [ember, skin] = ['--ember', '--surface-tint'].map(read);
    if (background !== 'paper') [paper, ink] = background === 'white' ? [[255, 255, 255], [26, 31, 46]] : [[0, 0, 0], [238, 238, 232]];
    this.dark = paper[0] + paper[1] + paper[2] < 380;
    const mix = (a, b, f) => a.map((v, k) => Math.round(v + f * (b[k] - v)));
    this.theme = {
      paperParts: paper.map((v) => v / 255), skin: pack(...skin),
      line: pack(...mix(skin, ink, this.dark ? 0.38 : 0.45)), over: pack(...mix(paper, ink, this.dark ? 0.12 : 0.72)), rim: pack(...mix(skin, ink, 0.9)),
      balls: defectColours(this.dark), faces: defectColours(this.dark, true),
      ink: (a) => text(ink, a), ember: (a) => text(ember, a), paper: (a) => text(paper, a),
    };
    this.themeFor = background;
    this.recolour();
  }

  recolour() {
    this.stale = true;
    this.invalidate();
  }

  #setSize() {
    for (const canvas of [this.base, this.over]) {
      canvas.width = Math.max(1, Math.round(this.camera.width * this.ratio));
      canvas.height = Math.max(1, Math.round(this.camera.height * this.ratio));
    }
  }

  #resize() {
    const { width, height } = this.stage.getBoundingClientRect(), zoom = this.camera.scale / this.camera.fitted;
    this.ratio = Math.min(3, window.devicePixelRatio || 1);
    this.camera.resize(width, height);
    this.#setSize();
    if (this.positions && (this.camera.following || !(zoom > 0))) this.fit();
    this.#draw();                                  // at once: changing the size has emptied the canvases
  }

  /** Farthest distance from the middle, and the middle itself */
  #measure() {
    const p = this.positions, n = this.N, middle = [0, 0, 0];
    for (let i = 0; i < 3 * n; i++) middle[i % 3] += p[i] / n;
    let far = 0;
    for (let i = 0; i < n; i++) far = Math.max(far, (p[3 * i] - middle[0]) ** 2 + (p[3 * i + 1] - middle[1]) ** 2 + (p[3 * i + 2] - middle[2]) ** 2);
    this.extent = Math.max(1e-3, Math.sqrt(far));
    this.middle = middle;
  }

  /** Some points that say how much room the shell takes */
  get outline() {
    const p = this.positions, every = Math.max(1, Math.floor(this.N / 1500)), out = [];
    for (let i = 0; i < this.N; i += every) out.push(p[3 * i], p[3 * i + 1], p[3 * i + 2]);
    return out;
  }

  fit() {
    if (!this.positions) return;
    this.#measure();
    const { camera, outline } = this, fit = (covered) => { camera.fit(outline, 0.07, covered, this.middle); return camera.scale; };
    const beside = { right: TOOLBAR }, above = { right: TOOLBAR, bottom: 0 }, card = this.card?.getBoundingClientRect();
    if (card?.width > 0) {                            // a card lies on the picture: next to it or above it, wherever there is more room
      const stage = this.over.getBoundingClientRect(), atRight = stage.right - card.right < 60;
      beside.right = atRight ? stage.right - card.left : 0.9 * stage.width;
      above.bottom = stage.bottom - card.top;
    }
    if (fit(above) < fit(beside)) fit(beside);
    else fit(above);
    this.fittedFor = this.extent;
    this.invalidate();
    this.app.emit('view');
  }

  /** A shell that grows stays in the picture. The view does not turn, and a tool that pulls does not make the picture jump. */
  #follow() {
    if (!this.camera.following || this.app.tool.busy?.()) return;
    const ratio = this.extent / this.fittedFor;
    if (Math.abs(ratio - 1) < 0.03) return;
    const f = ratio ** 0.2;
    this.fittedFor *= f;
    this.camera.scale /= f;
    this.camera.fitted /= f;
    this.camera.target = this.camera.target.map((t) => t * f);
    this.app.emit('view');
  }

  /** Look from a certain side: 'top', 'front', 'side' or 'slanted'. */
  lookFrom(name) {
    this.camera.axes = [...VIEWS[name]];
    this.fit();
  }

  /** Look straight at a vertex. */
  lookAt(i) {
    const back = [0, 1, 2].map((k) => this.normals[3 * i + k]), help = Math.abs(back[2]) < 0.95 ? [0, 0, 1] : [0, 1, 0];
    const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
    const right = cross(help, back), l = Math.hypot(...right), side = right.map((x) => x / l);
    this.camera.axes = [...side, ...cross(back, side), ...back];
    this.invalidate();
  }

  /** Tell which card covers a part of the picture. */
  cover(card) {
    this.card = card;
    if (this.camera.following) this.fit();
  }

  // ---------------------------------------------------------------- frames

  show(frame) {
    const fresh = frame.system !== this.frame?.system;
    if (fresh) this.scale.reset();
    this.frame = frame;
    this.positions = frame.positions;
    this.N = frame.positions.length / 3;
    if (frame.triangles) this.#connect(frame.triangles);
    this.#normals();
    if (fresh && this.camera.following) this.fit();
    else {
      this.#measure();
      this.#follow();
    }
    this.fresh = true;
    this.recolour();
  }

  /** Everything that follows from the triangles alone: edges, neighbours, the rim */
  #connect(triangles) {
    const { N } = this, t = triangles, twice = new Map(), degree = new Uint16Array(N), rim = new Uint8Array(N);
    this.triangles = t;
    for (let e = 0; e < t.length; e++) {
      const a = t[e], b = t[e % 3 === 2 ? e - 2 : e + 1], key = a < b ? a * N + b : b * N + a;
      twice.set(key, (twice.get(key) ?? 0) + 1);
    }
    this.edges = new Uint32Array(2 * twice.size);
    this.atRim = new Uint8Array(twice.size);
    let n = 0;
    for (const [key, count] of twice) {
      const a = Math.floor(key / N), b = key % N;
      this.edges[2 * n] = a;
      this.edges[2 * n + 1] = b;
      degree[a]++;
      degree[b]++;
      if (count === 1) this.atRim[n] = rim[a] = rim[b] = 1;
      n++;
    }
    this.degrees = degree;
    this.rim = rim;
  }

  #normals() {
    const { positions: p, triangles: t, N } = this, out = new Float32Array(3 * N);
    for (let f = 0; f < t.length; f += 3) {
      const a = 3 * t[f], b = 3 * t[f + 1], c = 3 * t[f + 2];
      const ux = p[b] - p[a], uy = p[b + 1] - p[a + 1], uz = p[b + 2] - p[a + 2], vx = p[c] - p[a], vy = p[c + 1] - p[a + 1], vz = p[c + 2] - p[a + 2];
      const x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
      for (const i of [a, b, c]) {
        out[i] += x;
        out[i + 1] += y;
        out[i + 2] += z;
      }
    }
    for (let i = 0; i < 3 * N; i += 3) {
      const l = Math.hypot(out[i], out[i + 1], out[i + 2]) || 1;
      out[i] /= l;
      out[i + 1] /= l;
      out[i + 2] /= l;
    }
    this.normals = out;
  }

  invalidate() {
    if (this.waiting) return;
    this.waiting = true;
    requestAnimationFrame((now) => {
      this.waiting = false;
      if (this.app.scene.view.spin && this.frame) {
        this.camera.spin(-0.35 * Math.min(0.1, (now - (this.spunAt ?? now)) / 1000));
        this.spunAt = now;
      } else this.spunAt = undefined;
      this.#draw();
      if (this.spunAt !== undefined) this.invalidate();
      if (!this.fresh) return;
      this.fresh = false;
      if (this.lastFrame) {
        const fps = 1000 / Math.max(1, now - this.lastFrame);
        this.fps = Number.isFinite(this.fps) ? 0.9 * this.fps + 0.1 * fps : fps;
      }
      this.lastFrame = now;
      this.app.emit('drawn');
    });
  }

  // ------------------------------------------------------- colours and parts

  degree(i) { return this.degrees[i]; }
  /** Does this vertex count as a defect? At the rim there is no usual number of neighbours. */
  isDefect(i) { return !this.rim[i] && this.degrees[i] !== 6; }

  /** One colour per vertex, or null for a plain colour */
  #colours(name) {
    const quantity = QUANTITIES[name], { scale, N, frame, theme } = this, values = frame.values[name];
    if (!quantity || (!quantity.kinds && values?.length !== N)) {
      scale.reset();
      return null;
    }
    scale.adapt(values ?? [], quantity, this.app.scene.view.map, this.dark);
    return Uint32Array.from({ length: N }, (_, i) => (quantity.kinds ? theme.faces[this.rim[i] ? 2 : kindOf(this.degrees[i])] : scale.colour(values[i])));
  }

  /** Everything that depends on the shell and not on where it is seen from */
  #prepare() {
    const { view } = this.app.scene, { N, frame: { status }, positions: p, theme } = this;
    if (this.themeFor !== view.background) this.readTheme();
    this.stale = false;
    const colours = this.#colours(view.colour);
    this.painter.setSkin({ positions: p, normals: this.normals, colours: colours ?? new Uint32Array(N).fill(theme.skin), triangles: this.triangles });

    // Balls
    this.radius = 0.2 * status.edge * view.size;
    if (this.balls.colour.length < N) this.balls = { ball: new Float32Array(4 * N), colour: new Uint32Array(N), n: 0 };
    const { ball, colour } = this.balls;
    let n = 0;
    if (view.balls !== 'none') for (let i = 0; i < N; i++) {
      const defect = this.isDefect(i);
      if (view.balls === 'defects' && !defect) continue;
      ball.set([p[3 * i], p[3 * i + 1], p[3 * i + 2], this.radius * (defect ? 1 : 0.55)], 4 * n);
      colour[n++] = theme.balls[defect ? kindOf(this.degrees[i]) : 2];
    }
    this.balls.n = n;

    // Edges. The rim of an open shell stands out.
    const m = this.edges.length / 2;
    if (!(this.lines.colour?.length >= m)) this.lines = { a: new Float32Array(3 * m), b: new Float32Array(3 * m), colour: new Uint32Array(m), n: 0 };
    const { lines, edges } = this, usual = colours ? theme.over : theme.line;
    lines.n = 0;
    for (let e = 0; e < m; e++) {
      if (!view.mesh && !this.atRim[e]) continue;
      const k = lines.n++, i = 3 * edges[2 * e], j = 3 * edges[2 * e + 1];
      for (let c = 0; c < 3; c++) {
        lines.a[3 * k + c] = p[i + c];
        lines.b[3 * k + c] = p[j + c];
      }
      lines.colour[k] = this.atRim[e] ? theme.rim : usual;
    }
  }

  // --------------------------------------------------------------- drawing

  #draw() {
    const { ink, camera, painter } = this;
    if (!this.ratio) return;
    ink.setTransform(this.ratio, 0, 0, this.ratio, 0, 0);
    ink.clearRect(0, 0, camera.width, camera.height);
    if (!this.frame) {
      painter.begin({ camera, paper: this.theme.paperParts, fog: [0, 1], reach: 1 });
      return;
    }
    const { view } = this.app.scene;
    if (this.stale) this.#prepare();
    this.eye = camera.eye;
    const aside = Math.hypot(...camera.target.map((t, k) => t - this.middle[k]));
    painter.begin({ camera, paper: this.theme.paperParts, fog: [0.85 * view.fog, this.extent], reach: this.extent + aside + 2 * this.radius });
    if (this.balls.n) painter.drawBalls(this.balls);
    // Edges get thinner when there are many on a few pixels
    const width = Math.min(1.3, Math.max(0.35, 0.09 * camera.scale * this.frame.status.edge)) * this.ratio;
    if (this.lines.n) painter.drawLines(this.lines, { width, lift: 0.0035 * this.extent });
    painter.drawSkin({ opacity: view.surface, facets: view.shading === 'facets' });
    this.#drawAxes();
    this.#drawChosen();
    this.app.paint(ink, this);
    this.app.emit('coloured');
  }

  /** Small arrows for the three directions, in a corner of the picture */
  #drawAxes() {
    const { ink, camera } = this, a = camera.axes, x = 44, y = camera.height - 44, long = 26;
    ink.save();
    ink.font = `600 11px ${getComputedStyle(document.documentElement).getPropertyValue('--font-sans')}`;
    ink.textAlign = 'center';
    ink.textBaseline = 'middle';
    ink.lineCap = 'round';
    ink.lineWidth = 1.8;
    [0, 1, 2].map((k) => ({ name: 'xyz'[k], dx: a[k], dy: -a[3 + k], near: a[6 + k] })).sort((p, q) => p.near - q.near).forEach(({ name, dx, dy, near }) => {
      ink.strokeStyle = ink.fillStyle = this.theme.ink(0.6 + 0.4 * near);
      ink.beginPath();
      ink.moveTo(x, y);
      ink.lineTo(x + long * dx, y + long * dy);
      ink.stroke();
      ink.fillText(name, x + (long + 9) * dx, y + (long + 9) * dy);
    });
    ink.restore();
  }

  get solid() { return this.app.scene.view.surface >= 0.99; }

  point(i) { return [this.positions[3 * i], this.positions[3 * i + 1], this.positions[3 * i + 2]]; }

  /** Is the outside of the shell at this vertex turned to the eye? An open shell can be seen from both sides. */
  #front(i) {
    if (!closed(this.app.scene)) return true;
    const p = this.positions, n = this.normals, e = this.eye ?? this.camera.eye;
    return n[3 * i] * (e[0] - p[3 * i]) + n[3 * i + 1] * (e[1] - p[3 * i + 1]) + n[3 * i + 2] * (e[2] - p[3 * i + 2]) > 0;
  }

  /** Where a vertex is on the screen: { x, y, r, front }, or null if it cannot be seen */
  place(i) {
    const [x, y, , s] = this.camera.toScreen(...this.point(i));
    if (!(s > 0)) return null;
    const front = this.#front(i);
    return front || !this.solid ? { x, y, r: this.radius * s, front } : null;
  }

  /** A ring around the vertex that is selected, and labels */
  #drawChosen() {
    const { ink, theme } = this, { labels } = this.app.scene.view, { chosen } = this.app;
    ink.save();
    const at = chosen >= 0 && chosen < this.N && this.place(chosen);
    if (at) {
      ink.lineWidth = 2.2;
      ink.strokeStyle = theme.ember(at.front ? 1 : 0.45);
      ink.beginPath();
      ink.arc(at.x, at.y, Math.max(6, at.r + 2.5), 0, TURN);
      ink.stroke();
    }
    if (labels !== 'none') {
      ink.font = `600 11px ${getComputedStyle(document.documentElement).getPropertyValue('--font-sans')}`;
      ink.textBaseline = 'middle';
      ink.textAlign = 'center';
      ink.lineJoin = 'round';
      ink.lineWidth = 3.5;
      for (let i = 0; i < Math.min(this.N, MOST_LABELS); i++) {
        const spot = this.place(i);
        if (!spot) continue;
        ink.globalAlpha = spot.front ? 1 : 0.35;
        ink.strokeStyle = theme.paper(0.85);
        ink.fillStyle = theme.ink(1);
        const text = String(labels === 'index' ? i : this.degree(i));
        ink.strokeText(text, spot.x, spot.y);
        ink.fillText(text, spot.x, spot.y);
      }
    }
    ink.restore();
  }

  // --------------------------------------------------------------- pointer

  /** What is under a point on the screen: { sx, sy, vertex, edge }. vertex is -1 and edge is null next to the shell. */
  look(sx, sy) {
    const out = { sx, sy, vertex: -1, edge: null };
    if (!this.frame) return out;
    const { positions: p, triangles: t } = this, [from, d] = this.camera.ray(sx, sy);
    let nearest = Infinity, face = -1, w = null;
    for (let f = 0; f < t.length; f += 3) {              // the first triangle on the way of the ray (Möller and Trumbore)
      const a = 3 * t[f], b = 3 * t[f + 1], c = 3 * t[f + 2];
      const ux = p[b] - p[a], uy = p[b + 1] - p[a + 1], uz = p[b + 2] - p[a + 2], vx = p[c] - p[a], vy = p[c + 1] - p[a + 1], vz = p[c + 2] - p[a + 2];
      const px = d[1] * vz - d[2] * vy, py = d[2] * vx - d[0] * vz, pz = d[0] * vy - d[1] * vx, det = ux * px + uy * py + uz * pz;
      if (Math.abs(det) < 1e-12) continue;
      const sx_ = from[0] - p[a], sy_ = from[1] - p[a + 1], sz = from[2] - p[a + 2], u = (sx_ * px + sy_ * py + sz * pz) / det;
      if (u < 0 || u > 1) continue;
      const qx = sy_ * uz - sz * uy, qy = sz * ux - sx_ * uz, qz = sx_ * uy - sy_ * ux, v = (d[0] * qx + d[1] * qy + d[2] * qz) / det;
      if (v < 0 || u + v > 1) continue;
      const at = (vx * qx + vy * qy + vz * qz) / det;
      if (at > 0 && at < nearest) {
        nearest = at;
        face = f;
        w = [1 - u - v, u, v];
      }
    }
    if (face >= 0) {
      out.vertex = t[face + w.indexOf(Math.max(...w))];
      const far = w.indexOf(Math.min(...w));
      out.edge = [t[face + ((far + 1) % 3)], t[face + ((far + 2) % 3)]];
      return out;
    }
    let best = 12 * 12;                                  // just beside the shell a vertex can still be meant
    for (let i = 0; i < this.N; i++) {
      const [x, y, , s] = this.camera.toScreen(p[3 * i], p[3 * i + 1], p[3 * i + 2]), far = (sx - x) ** 2 + (sy - y) ** 2;
      if (s > 0 && far < best && (!this.solid || this.#front(i))) {
        best = far;
        out.vertex = i;
      }
    }
    return out;
  }

  /** Where a vertex goes that is dragged to a place on the screen: in a plane parallel to the screen */
  carry(from, sx, sy) {
    const [start, d] = this.camera.ray(sx, sy), back = this.camera.axes.slice(6), dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    const way = dot(from.map((x, k) => x - start[k]), back) / dot(d, back);
    return start.map((x, k) => x + way * d[k]);
  }

  /** Move by hand: 'turn', 'move' or 'zoom' */
  steer(how, dx, dy) {
    if (how === 'zoom') return this.zoom(Math.exp(-0.008 * dy));
    if (how === 'turn') this.camera.rotate(dx, dy);
    else this.camera.pan(dx, dy);
    this.app.emit('view');
    this.invalidate();
  }

  zoom(factor, sx = this.camera.width / 2, sy = this.camera.height / 2) {
    this.camera.zoomAt(sx, sy, factor);
    this.app.emit('view');
    this.invalidate();
  }

  #listen() {
    const canvas = this.over;
    const at = (event) => {
      const rect = canvas.getBoundingClientRect(), { shiftKey: shift, ctrlKey: ctrl, altKey: alt, metaKey: meta } = event;
      return { ...this.look(event.clientX - rect.left, event.clientY - rect.top), shift, ctrl, alt, meta };
    };
    const touches = new Map();
    let down = null, before = null;

    canvas.addEventListener('blur', () => canvas.classList.remove('by-pointer'));
    canvas.addEventListener('pointerdown', (event) => {
      canvas.classList.add('by-pointer');            // the frame that marks the focus is for the keyboard
      canvas.setPointerCapture(event.pointerId);
      if (document.activeElement !== canvas) document.activeElement?.blur();      // so that shortcuts do not end up in a control
      const p = at(event);
      if (event.pointerType === 'touch') touches.set(event.pointerId, p);
      if (touches.size === 2) {                    // two fingers: move and zoom
        if (down?.tool) this.app.tool.cancel?.();
        down = null;
        return;
      }
      // On a Mac, a click with Ctrl can come as one with the right button.
      const main = event.button === 0 || p.ctrl;
      down = { p, moved: false, main, tool: main && this.app.tool.start?.(p) === true, how: !main ? 'zoom' : p.shift ? 'move' : this.app.tool.moves ?? 'turn' };
      if (down.tool) this.invalidate();
    });

    canvas.addEventListener('pointermove', (event) => {
      const p = at(event);
      if (touches.has(event.pointerId) && touches.size === 2) {
        const [a, b] = [...touches.values()], other = a === touches.get(event.pointerId) ? b : a, last = touches.get(event.pointerId);
        const d0 = Math.hypot(last.sx - other.sx, last.sy - other.sy), d1 = Math.hypot(p.sx - other.sx, p.sy - other.sy);
        this.camera.pan((p.sx - last.sx) / 2, (p.sy - last.sy) / 2);
        touches.set(event.pointerId, p);
        this.zoom(d1 / Math.max(1, d0), (p.sx + other.sx) / 2, (p.sy + other.sy) / 2);
        return;
      }
      if (touches.has(event.pointerId)) touches.set(event.pointerId, p);
      this.pointer = p;
      if (down) {
        if (!down.moved && Math.hypot(p.sx - down.p.sx, p.sy - down.p.sy) < 4) return;
        const last = down.last ?? down.p;
        if (down.tool) this.app.tool.drag(p);
        else {
          this.steer(down.how, p.sx - last.sx, p.sy - last.sy);
          canvas.classList.add('is-dragging');
        }
        down.moved = true;
        down.last = p;
        this.invalidate();
      }
      this.app.emit('hover', p);
      if (this.app.tool.paint) this.invalidate();
    });

    const up = (event) => {
      const p = at(event), was = down;
      touches.delete(event.pointerId);
      down = null;
      canvas.classList.remove('is-dragging');
      if (!was) return;
      if (event.type === 'pointercancel') this.app.tool.cancel?.();
      else if (was.tool && was.moved) this.app.tool.end(p);
      else if (!was.moved && was.main) {
        this.app.tool.cancel?.();
        // The keys that were held when the button went down are the ones that count.
        const click = { ...p, shift: was.p.shift, ctrl: was.p.ctrl, alt: was.p.alt, meta: was.p.meta };
        const twice = before && event.timeStamp - before.time < 400 && Math.hypot(p.sx - before.sx, p.sy - before.sy) < 6 && !(click.shift || click.ctrl || click.alt || click.meta);
        if (twice && this.app.tool.twice) this.app.tool.twice({ ...click, vertex: before.vertex });
        else this.app.tool.click?.(click);
        before = twice ? null : { sx: p.sx, sy: p.sy, time: event.timeStamp, vertex: p.vertex };
      }
      if (event.pointerType === 'touch') this.pointer = null;
      this.invalidate();
    };
    canvas.addEventListener('pointerup', up);
    canvas.addEventListener('pointercancel', up);
    canvas.addEventListener('pointerleave', () => {
      this.pointer = null;
      this.app.emit('hover', null);
      this.invalidate();
    });
    canvas.addEventListener('wheel', (event) => {
      event.preventDefault();
      const rect = canvas.getBoundingClientRect(), lines = event.deltaMode === 1 ? 16 : 1;
      this.zoom(Math.exp(-event.deltaY * lines * (event.ctrlKey ? 0.01 : 0.0016)), event.clientX - rect.left, event.clientY - rect.top);
    }, { passive: false });
    canvas.addEventListener('contextmenu', (event) => event.preventDefault());
    canvas.addEventListener('keydown', (event) => {
      const way = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[event.key];
      if (!way) return;
      event.preventDefault();
      this.steer(event.shiftKey ? 'move' : 'turn', 24 * way[0], 24 * way[1]);
    });
  }

  /** The picture as one canvas, for export. factor: how many times more pixels than on screen in each direction. */
  compose(factor = 1) {
    const { ratio, painter: { gl } } = this, most = Math.min(8192, gl.getParameter(gl.MAX_RENDERBUFFER_SIZE), ...gl.getParameter(gl.MAX_VIEWPORT_DIMS));
    this.ratio = Math.min(ratio * factor, most / Math.max(this.camera.width, this.camera.height));
    this.#setSize();
    this.#draw();
    const out = document.createElement('canvas');
    out.width = this.base.width;
    out.height = this.base.height;
    const ink = out.getContext('2d');
    ink.drawImage(this.base, 0, 0);
    ink.drawImage(this.over, 0, 0);
    const drawn = this.ratio;
    this.ratio = ratio;
    this.#setSize();
    this.#draw();
    return { picture: out, ratio: drawn };
  }
}
