// What the colours mean, on the picture and in an exported one.

import { NEIGHBOURS, QUANTITIES, kindOf, unpack } from '../view/colour.js';
import { $, format, h } from './dom.js';

/** Scales in use: [{ title, unit, swatches: [[colour, name]] } or { title, unit, scale }] */
function active(app) {
  const { viewer, scene: { view } } = app, list = [], { quantity } = viewer.scale, coloured = quantity && quantity === QUANTITIES[view.colour];
  if (coloured && !quantity.kinds) list.push({ title: quantity.label, unit: quantity.unit, scale: viewer.scale });
  const kinds = new Set();
  for (let i = 0; i < viewer.N; i++) if (viewer.isDefect(i)) kinds.add(kindOf(viewer.degree(i)));
  const skin = coloured && quantity.kinds;
  if (skin || (view.balls !== 'none' && kinds.size)) {
    if (skin || view.balls === 'all') kinds.add(2);
    const colours = skin && view.balls === 'none' ? viewer.theme.faces : viewer.theme.balls;
    list.push({ title: QUANTITIES.neighbours.label, swatches: [...kinds].sort((p, q) => p - q).map((k) => [skin && k === 2 ? viewer.theme.faces[2] : colours[k], NEIGHBOURS[k]]) });
  }
  return list;
}

const gradient = (colours) => `linear-gradient(to right, ${Array.from({ length: 17 }, (_, i) => unpack(colours[Math.min(255, i * 16)])).join(', ')})`;
/** Both ends of a scale, and the middle if it means something, with enough digits to tell them apart */
const ends = ({ low, high, quantity }) => {
  const digits = Math.max(3, Math.min(8, Math.ceil(Math.log10(Math.max(Math.abs(low), Math.abs(high)) / (high - low))) + 2)) || 3;
  const text = (v) => (digits > 3 && Math.abs(v) >= 1 && Math.abs(v) < 1e7 ? String(Number(v.toPrecision(digits))).replace('-', '−') : format(v));
  return (quantity.centre !== undefined ? [low, quantity.centre, high] : [low, high]).map(text);
};

export function updateLegends(app) {
  $('legends').replaceChildren(...active(app).map(({ title, unit, swatches, scale }) => h('div', { class: 'legend' }, h('div', { class: 'legend__title' }, title, unit && h('span', {}, ` ${unit}`)), ...(swatches
    ? [h('div', { class: 'legend__steps' }, ...swatches.map(([colour, name]) => h('div', {}, h('i', { style: `background:${unpack(colour)}` }), name)))]
    : [h('div', { class: 'legend__bar', style: `background:${gradient(scale.table)}` }), h('div', { class: 'legend__labels' }, ...ends(scale).map((text) => h('span', {}, text)))]))));
}

/** Draw the legends and a line of text with the main settings into an exported picture. */
export function drawLegends(ink, app, canvas, ratio) {
  const css = getComputedStyle(document.documentElement), font = css.getPropertyValue('--font-sans').trim(), { theme } = app.viewer;
  ink.save();
  ink.scale(ratio, ratio);
  const width = canvas.width / ratio, height = canvas.height / ratio;
  const box = (x, top, w, tall) => {
    ink.fillStyle = theme.paper(0.88);
    ink.beginPath();
    ink.roundRect(x, top, w, tall, 6);
    ink.fill();
    ink.fillStyle = theme.ink(1);
  };
  ink.textBaseline = 'top';
  active(app).forEach(({ title, unit, swatches, scale }, row) => {
    const top = 12 + 60 * row;
    box(12, top, 200, 52);
    ink.font = `600 12px ${font}`;
    ink.textAlign = 'left';
    ink.fillText(unit ? `${title} (${unit})` : title, 22, top + 7);
    const bars = swatches ? swatches.map(([colour]) => colour) : Array.from({ length: 180 }, (_, i) => scale.colour(scale.low + ((i + 0.5) / 180) * (scale.high - scale.low)));
    bars.forEach((colour, i) => {
      ink.fillStyle = unpack(colour);
      ink.fillRect(22 + (i * 180) / bars.length, top + 24, 180 / bars.length + 0.5, 9);
    });
    ink.fillStyle = theme.ink(1);
    ink.font = `11px ${font}`;
    const marks = swatches ? swatches.map(([, name]) => name) : ends(scale);
    marks.forEach((mark, i) => {
      ink.textAlign = swatches ? 'center' : i === 0 ? 'left' : i === marks.length - 1 ? 'right' : 'center';
      ink.fillText(mark, swatches ? 22 + (180 * (i + 0.5)) / marks.length : 22 + (180 * i) / (marks.length - 1), top + 37);
    });
  });
  const line = app.describe();
  ink.font = `11px ${font}`;
  ink.textAlign = 'left';
  const w = ink.measureText(line).width;
  box(width - w - 28, height - 32, w + 16, 22);
  ink.fillText(line, width - w - 20, height - 26);
  ink.restore();
}
