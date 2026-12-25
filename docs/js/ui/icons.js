// Icons. The first group is copied from WebABP; the rest is drawn in the same style.

const ICONS = {
  'visualisation': `<path d="M2.5 12 C 5 7.5 8.5 5.5 12 5.5 C 15.5 5.5 19 7.5 21.5 12 C 19 16.5 15.5 18.5 12 18.5 C 8.5 18.5 5 16.5 2.5 12 Z"/><circle cx="12" cy="12" r="2.8"/><circle cx="12" cy="12" r="0.9" fill="currentColor" stroke="none"/>`,
  'analysis': `<polyline points="3 4 3 21 21 21"/><polyline points="5.5 16 9.5 11 13.5 13.5 19 6.5"/><circle cx="5.5" cy="16" r="1.2" fill="currentColor" stroke="none"/><circle cx="9.5" cy="11" r="1.2" fill="currentColor" stroke="none"/><circle cx="13.5" cy="13.5" r="1.2" fill="currentColor" stroke="none"/><circle cx="19" cy="6.5" r="1.2" fill="currentColor" stroke="none"/>`,
  'parameters': `<line x1="3" y1="6" x2="21" y2="6"/><circle cx="9" cy="6" r="2"/><line x1="3" y1="12" x2="21" y2="12"/><circle cx="16" cy="12" r="2"/><line x1="3" y1="18" x2="21" y2="18"/><circle cx="7" cy="18" r="2"/>`,
  'export': `<polyline points="3 14 3 20 21 20 21 14"/><line x1="12" y1="3" x2="12" y2="14"/><polyline points="7.5 9.5 12 14 16.5 9.5"/>`,
  'notes': `<path d="M6 3 H 15 L 19 7 V 21 H 6 Z"/><polyline points="15 3 15 7 19 7"/><line x1="9" y1="12" x2="14" y2="12"/><line x1="9" y1="15.5" x2="13" y2="15.5"/><path d="M9.4 18.8 C 9.4 17 10.4 16.4 11.4 16.4 C 12.4 16.4 13.4 17 13.4 18.8 L 13.4 19 L 14.4 19 M 9.4 19 L 8.4 19"/>`,
  'credits': `<circle cx="12" cy="12" r="9"/><line x1="12" y1="11" x2="12" y2="16.5"/><circle cx="12" cy="8" r="0.6" fill="currentColor" stroke="none"/>`,
  'run': `<polygon points="7 4 20 12 7 20"/>`,
  'pause': `<rect x="6.5" y="4.5" width="3.5" height="15" rx="0.5"/><rect x="14" y="4.5" width="3.5" height="15" rx="0.5"/>`,
  'reset': `<path d="M20 12 A 8 8 0 1 1 6.5 6.4"/><polyline points="4 3 6.5 6.4 10 5.5"/>`,
  'snapshot': `<path d="M3 7 H 7.5 L 9 4.5 H 15 L 16.5 7 H 21 V 19 H 3 Z"/><circle cx="12" cy="13" r="3.5"/><line x1="12" y1="10" x2="12" y2="15.5"/><polyline points="10 13.5 12 15.5 14 13.5"/>`,
  'theme-dark': `<path d="M20.5 14.5 A 8.5 8.5 0 1 1 9.5 3.5 A 7 7 0 0 0 20.5 14.5 Z"/>`,
  'theme-light': `<circle cx="12" cy="12" r="4"/><line x1="12" y1="2" x2="12" y2="4.5"/><line x1="12" y1="19.5" x2="12" y2="22"/><line x1="2" y1="12" x2="4.5" y2="12"/><line x1="19.5" y1="12" x2="22" y2="12"/><line x1="4.93" y1="4.93" x2="6.7" y2="6.7"/><line x1="17.3" y1="17.3" x2="19.07" y2="19.07"/><line x1="4.93" y1="19.07" x2="6.7" y2="17.3"/><line x1="17.3" y1="6.7" x2="19.07" y2="4.93"/>`,
  'collapse': `<rect x="3" y="4" width="18" height="16" rx="1.5"/><line x1="9" y1="4" x2="9" y2="20"/><polyline points="16 9 13 12 16 15"/>`,
  'expand': `<rect x="3" y="4" width="18" height="16" rx="1.5"/><line x1="9" y1="4" x2="9" y2="20"/><polyline points="13 9 16 12 13 15"/>`,

  // WebVM and WebSAMoS
  'look': `<path d="M6 3.5 L18.5 12.5 L12.6 13.6 L15.8 19.8 L13 21.2 L9.9 15 L6 19 Z"/>`,
  'lasso': `<path d="M8.2 15.6 C 4.6 14.6 3 12.6 3 10.2 C 3 6.6 7 4 12 4 C 17 4 21 6.6 21 10.2 C 21 13.8 17 16.4 12 16.4 C 11.4 16.4 10.9 16.4 10.3 16.3" stroke-dasharray="3 2.6"/><circle cx="8.6" cy="16.6" r="2"/><path d="M8.2 18.6 C 8.2 20.2 7 21 5.4 21"/>`,
  'step': `<polygon points="5 4 15 12 5 20"/><line x1="19" y1="4.5" x2="19" y2="19.5"/>`,
  'recenter': `<polyline points="3 8 3 3 8 3"/><polyline points="16 3 21 3 21 8"/><polyline points="21 16 21 21 16 21"/><polyline points="8 21 3 21 3 16"/><circle cx="12" cy="12" r="2"/>`,
  'turn': `<ellipse cx="12" cy="12" rx="9" ry="3.6"/><path d="M12 3 C 16 5.5 16 18.5 12 21"/><polyline points="14.6 18.2 12 21 9.8 18.4"/>`,
  'move': `<line x1="12" y1="3" x2="12" y2="21"/><line x1="3" y1="12" x2="21" y2="12"/><polyline points="9.5 5.5 12 3 14.5 5.5"/><polyline points="9.5 18.5 12 21 14.5 18.5"/><polyline points="5.5 9.5 3 12 5.5 14.5"/><polyline points="18.5 9.5 21 12 18.5 14.5"/>`,

  // WebThomson
  'undo': `<path d="M8.5 5 L4 9.5 L8.5 14"/><path d="M4 9.5 H14.5 A 5 5 0 0 1 14.5 19.5 H9"/>`,
  'eye': `<circle cx="12" cy="12" r="8.6"/><circle cx="12" cy="12" r="2.4" fill="currentColor"/>`,

  // WebShell
  'shell': `<path d="M12 2.8 L20 7.4 V16.6 L12 21.2 L4 16.6 V7.4 Z"/><path d="M12 7.6 L16.4 14.8 H7.6 Z M12 2.8 V7.6 M20 7.4 L12 7.6 L4 7.4 L7.6 14.8 L4 16.6 M20 7.4 L16.4 14.8 L20 16.6 M7.6 14.8 L12 21.2 L16.4 14.8" stroke-width="1.1"/>`,
  'material': `<path d="M3 17 C 7 17 7 7 12 7 C 17 7 17 17 21 17"/><path d="M3 20.5 C 8 20.5 8 10.5 12 10.5 C 16 10.5 16 20.5 21 20.5"/><line x1="12" y1="2" x2="12" y2="4.6"/>`,
  'growth': `<path d="M12 21 V11"/><path d="M12 13 C 12 8 8.5 6 4 6 C 4 11 7.5 13 12 13 Z"/><path d="M12 10.5 C 12 6.5 15 4 20 4 C 20 8.8 16.5 10.5 12 10.5 Z"/>`,
  'pull': `<path d="M3 18 H7.5 C 11 18 10.5 9 12.5 9 C 14.5 9 14 18 17.5 18 H21"/><circle cx="12.5" cy="8.6" r="1.7" fill="currentColor"/><line x1="12.5" y1="5.4" x2="12.5" y2="2.4"/><polyline points="10.6 4 12.5 2.2 14.4 4"/>`,
  'grow': `<circle cx="12" cy="12" r="3.2"/><path d="M12 6 V2.5 M12 18 V21.5 M6 12 H2.5 M18 12 H21.5"/><polyline points="10.4 4 12 2.4 13.6 4"/><polyline points="10.4 20 12 21.6 13.6 20"/><polyline points="4 10.4 2.4 12 4 13.6"/><polyline points="20 10.4 21.6 12 20 13.6"/>`,
  'shrink': `<circle cx="12" cy="12" r="2.6"/><path d="M12 2.5 V7 M12 21.5 V17 M2.5 12 H7 M21.5 12 H17"/><polyline points="10.4 5.6 12 7.2 13.6 5.6"/><polyline points="10.4 18.4 12 16.8 13.6 18.4"/><polyline points="5.6 10.4 7.2 12 5.6 13.6"/><polyline points="18.4 10.4 16.8 12 18.4 13.6"/>`,
  'flip': `<path d="M12 3 L20 12 L12 21 L4 12 Z"/><line x1="12" y1="3" x2="12" y2="21" stroke-dasharray="2.2 2.4"/><line x1="4" y1="12" x2="20" y2="12" stroke-width="2.4"/>`,
  'split': `<path d="M12 3 L20 12 L12 21 L4 12 Z"/><path d="M4 12 H20 M12 3 V21" stroke-width="1.2"/><circle cx="12" cy="12" r="2.4" fill="currentColor"/>`,
  'merge': `<path d="M2.5 12 H8.5 M21.5 12 H15.5"/><polyline points="6.2 9.4 8.8 12 6.2 14.6"/><polyline points="17.8 9.4 15.2 12 17.8 14.6"/><circle cx="12" cy="12" r="1.8" fill="currentColor"/>`,
};

export function icon(name, size = 20) {
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="${size}" height="${size}" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${ICONS[name]}</svg>`;
}
