// Copy buttons, the critter's eyes and the small demo. The page works without this file.
const de = document.documentElement.lang === 'de'; document.documentElement.classList.add('js');
for (const b of document.querySelectorAll('[data-copy]')) b.addEventListener('click', async () => {
  const code = b.parentElement.querySelector('code');
  try { await navigator.clipboard.writeText(code.textContent); b.textContent = de ? 'Kopiert' : 'Copied'; }
  catch { getSelection().selectAllChildren(code); b.textContent = de ? 'Strg+C drücken' : 'Press Ctrl+C'; }
  setTimeout(() => { b.textContent = de ? 'Kopieren' : 'Copy'; }, 1800);
});
const critter = document.querySelector('.critter'), shine = critter.querySelector('.shine'), nose = critter.querySelector('.nose');
if (matchMedia('(pointer: fine) and (prefers-reduced-motion: no-preference)').matches) addEventListener('pointermove', e => {
  const r = critter.getBoundingClientRect(); if (r.bottom < 0) return;
  const x = e.clientX - r.left - r.width / 2, y = e.clientY - r.top - r.height * .6, d = Math.hypot(x, y) || 1, k = Math.min(1, d / 300);
  shine.style.transform = `translate(${x / d * k * 3.4}px, ${y / d * k * 4.2}px)`;
  nose.style.transform = `translate(${x / d * k * 1.8}px, ${y / d * k * 1.2}px)`;
}, { passive: true });

// ---- Demo: a list you can use with the keyboard, like in the app
{
  const t = (en, d) => de ? d : en, img = (de ? '../' : '') + 'img/';
  const pic = (name, file, size) => ({ name, size, kind: t('Image', 'Bild'), img: img + file, alt: t('Hills at dusk', 'Hügel in der Dämmerung') }), txt = (name, size, text) => ({ name, size, kind: 'Text', text });
  const tree = [
    { name: t('Holiday', 'Urlaub'), kids: [pic(t('hills.jpg', 'huegel.jpg'), 'demo-hills.webp', '3.4 MB'), pic(t('evening.jpg', 'abend.jpg'), 'demo-lake.webp', '2.9 MB'), txt(t('packing list.txt', 'packliste.txt'), '1 KB', t('Tent\nSleeping bag\nHead torch\nCharger (you always forget it)', 'Zelt\nSchlafsack\nStirnlampe\nLadekabel (vergisst du immer)'))] },
    { name: t('Recipes', 'Rezepte'), kids: [txt(t('pancakes.md', 'pfannkuchen.md'), '1 KB', t('# Pancakes\n\n250 g flour\n500 ml milk\n3 eggs\n1 pinch of salt\n\nLet it rest for 20 minutes.', '# Pfannkuchen\n\n250 g Mehl\n500 ml Milch\n3 Eier\n1 Prise Salz\n\n20 Minuten ruhen lassen.')), txt(t('soup.md', 'suppe.md'), '1 KB', t('# Tomato soup\n\n1 kg tomatoes\n2 onions\nBasil', '# Tomatensuppe\n\n1 kg Tomaten\n2 Zwiebeln\nBasilikum'))] },
    txt('hello.cpp', '1 KB', '#include <print>\n\nint main() {\n    std::println("Hello, Snuffle!");\n}'),
    txt(t('notes.txt', 'notizen.txt'), '1 KB', t('Call the landlord\nBuy cat food\nBack up the photos', 'Vermieter anrufen\nKatzenfutter kaufen\nFotos sichern')),
    pic(t('sunset.jpg', 'sonnenuntergang.jpg'), 'demo-hills.webp', '5.1 MB'),
    txt(t('todo.md', 'aufgaben.md'), '1 KB', t('- [x] Try Snuffle\n- [ ] Tidy up Downloads', '- [x] Snuffle ausprobieren\n- [ ] Downloads aufräumen')),
  ];
  const el = (tag, cls, text) => { const e = document.createElement(tag); if (cls) e.className = cls; if (text !== undefined) e.textContent = text; return e; };
  const svg = (d, box = 20) => { const s = document.createElementNS('http://www.w3.org/2000/svg', 'svg'); s.setAttribute('viewBox', '0 0 20 20'); s.setAttribute('width', box); s.setAttribute('height', box); s.setAttribute('aria-hidden', 'true'); for (const [path, f, line] of d) { const p = document.createElementNS('http://www.w3.org/2000/svg', 'path'); p.setAttribute('d', path); p.setAttribute('fill', f); if (line) { p.setAttribute('stroke', line); p.setAttribute('stroke-width', 1.8); p.setAttribute('stroke-linecap', 'round'); p.setAttribute('stroke-linejoin', 'round'); } s.append(p); } return s; };
  const folder = [['M2 5a2 2 0 0 1 2-2h3.500l2 2H16a2 2 0 0 1 2 2v2H2z', '#2f8fd6'], ['M2 7.500h16V15a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2z', '#62bdf5']], sheet = [['M4 1.500h8l4 4v13H4z', '#f1f2f4'], ['M12 1.500l4 4h-4z', '#b9bdc4']];
  const icon = f => f.kids ? svg(folder) : svg(f.img ? [...sheet, ['M6 15l3-4 2 2.500 1.200-1.500L14.500 15z', '#3fae6a']] : [...sheet, ['M6.500 9h7M6.500 12h7M6.500 15h4', 'none', '#8d929b']]);
  const win = el('div', 'win'), bar = el('div', 'bar'), dots = el('span', 'dots'), filter = el('span', 'filter'), cols = el('div', 'cols'), list = el('div', 'list'), foot = el('div', 'foot'), count = el('span'), go = el('button', '', t('Quick Look', 'Schnellvorschau')), look = el('div', 'look');
  dots.append(el('i'), el('i'), el('i')); dots.setAttribute('aria-hidden', 'true'); bar.append(dots, el('span', '', t('Home', 'Persönlicher Ordner')), filter); cols.append(el('span', '', 'Name'), el('span', '', t('Size', 'Größe')), el('span', '', t('Kind', 'Art'))); cols.setAttribute('aria-hidden', 'true');
  list.tabIndex = 0; list.setAttribute('role', 'tree'); list.setAttribute('aria-label', t('Demo file list', 'Dateiliste zum Ausprobieren')); filter.setAttribute('role', 'status'); go.type = 'button'; foot.append(count, go); look.hidden = true; look.setAttribute('role', 'group'); win.append(bar, cols, list, foot, look); document.getElementById('demo').append(win);
  let rows = [], now = tree[0], word = '', last = 0;
  const flat = (l, deep = 0, up = null) => l.flatMap(f => { const hit = !word || f.name.toLowerCase().includes(word.toLowerCase()), kids = f.kids && (f.open || word) ? flat(f.kids, deep + 1, f) : []; return hit || kids.length ? [{ f, deep, up }, ...kids] : []; });
  const draw = () => {
    rows = flat(tree); if (!rows.some(r => r.f === now)) now = (rows.find(r => r.f.name.toLowerCase().includes(word.toLowerCase())) || rows[0] || {}).f;
    list.replaceChildren(...rows.map(({ f, deep }, i) => {
      const r = el('div', f === now ? 'row on' : 'row'), b = el('b'); r.id = 'demo-' + i; r.setAttribute('role', 'treeitem'); r.setAttribute('aria-level', deep + 1); r.setAttribute('aria-selected', f === now); r.style.setProperty('--deep', deep);
      if (f.kids) { r.setAttribute('aria-expanded', !!(f.open || word)); const c = svg([['M7 5l5 5-5 5', 'none', '#a6a8ad']], 12); c.classList.add('turn'); c.addEventListener('pointerdown', e => { e.stopPropagation(); now = f; f.open = !f.open; draw(); list.focus({ preventScroll: true }); }); b.append(c); } else { const gap = el('i'); gap.style.width = '12px'; b.append(gap); }
      b.append(icon(f), el('em', '', f.name)); r.append(b, el('span', '', f.kids ? '–' : f.size), el('span', '', f.kids ? t('Folder', 'Ordner') : f.kind));
      r.addEventListener('pointerdown', () => { const again = now === f && Date.now() - last < 450; last = Date.now(); now = f; if (again) act(); else draw(); }); return r;
    }));
    const i = rows.findIndex(r => r.f === now), row = list.children[i]; if (row) { list.setAttribute('aria-activedescendant', row.id); const a = row.offsetTop - list.offsetTop; if (a < list.scrollTop) list.scrollTop = a - 5; else if (a + row.offsetHeight > list.scrollTop + list.clientHeight) list.scrollTop = a + row.offsetHeight - list.clientHeight + 5; } else list.removeAttribute('aria-activedescendant');
    filter.textContent = word || t('Type to filter', 'Tippen filtert'); filter.classList.toggle('on', !!word); count.textContent = rows.length ? rows.length + (rows.length === 1 ? t(' item', ' Objekt') : t(' items', ' Objekte')) : t('Nothing found, Esc clears', 'Nichts gefunden, Esc löscht'); go.disabled = !now;
    if (!look.hidden) show();
  };
  const show = () => {
    if (!now) { look.hidden = true; return; }
    const h = el('header'), x = el('button'), n = el('span', '', now.name); x.type = 'button'; x.setAttribute('aria-label', t('Close preview', 'Vorschau schließen')); x.addEventListener('click', () => { look.hidden = true; list.focus({ preventScroll: true }); });
    h.append(x, n, el('small', '', now.kids ? t('Folder', 'Ordner') : now.kind + ' · ' + now.size)); let body;
    if (now.img) { body = el('img'); body.src = now.img; body.alt = now.alt; } else body = el('pre', '', now.kids ? now.kids.map(k => k.name).join('\n') : now.text);
    look.setAttribute('aria-label', now.name); look.replaceChildren(h, body); if (look.hidden) { const row = list.children[rows.findIndex(r => r.f === now)]; if (row) look.style.setProperty('--from', row.offsetTop - list.scrollTop + 'px'); look.hidden = false; }
  };
  const act = () => { if (now && now.kids) { now.open = !now.open; draw(); } else show(); };
  go.addEventListener('click', () => { if (look.hidden) show(); else look.hidden = true; list.focus({ preventScroll: true }); });
  list.addEventListener('keydown', e => {
    if (e.ctrlKey || e.metaKey || e.altKey || e.key === 'Tab') return;
    const i = rows.findIndex(r => r.f === now), k = e.key; let used = true;
    if (k === 'ArrowDown') now = (rows[i + 1] || rows[i] || {}).f; else if (k === 'ArrowUp') now = (rows[i - 1] || rows[i] || {}).f; else if (k === 'Home') now = (rows[0] || {}).f; else if (k === 'End') now = (rows.at(-1) || {}).f;
    else if (k === 'ArrowRight') { if (now && now.kids) { if (now.open) now = now.kids[0]; else now.open = true; } } else if (k === 'ArrowLeft') { if (now && now.kids && now.open) now.open = false; else if (rows[i] && rows[i].up) now = rows[i].up; }
    else if (k === ' ' && look.hidden) show(); else if (k === ' ') look.hidden = true; else if (k === 'Enter') act();
    else if (k === 'Escape' && (!look.hidden || word)) { if (!look.hidden) look.hidden = true; else word = ''; } else if (k === 'Backspace' && word) word = word.slice(0, -1);
    else if (k.length === 1 && look.hidden) { word += k; now = (flat(tree).find(r => r.f.name.toLowerCase().includes(word.toLowerCase())) || {}).f; } else used = false;
    if (used) { e.preventDefault(); draw(); }
  });
  draw();
}
