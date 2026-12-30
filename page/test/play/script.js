/* Play's test script: every line of sequence.md, done on the built page, with what should happen and whether it did.
     node page/test/play/script.js [page.html] [results.md]
   It writes results.md beside this file and exits 1 on any fail. It needs Playwright with Chromium. The page's clock
   is run forward by the script, so a loop of 20 s takes no time. Lines only a real FM-1 can show are listed as not
   tested, never as passed. page/test/run.sh holds the installer; this holds Play.
   Two files say what's right, so the page isn't only compared with itself: moves.txt, which tools/screens/play.sh writes
   from the firmware's own code (the control that led to each screen), and words.txt, every word of Play as last read
   against the firmware, with its white boxes and its screens. When a word changes, read it against app/ first, then write words.txt again:
     node page/test/play/script.js --words */
'use strict';
const {chromium} = require('playwright'), fs = require('fs'), path = require('path'), url = require('url');
const root = path.resolve(__dirname, '../../..');
const keep = process.argv[2] === '--words' && process.argv.splice(2, 1).length > 0;
const file = path.resolve(process.argv[2] || path.join(root, 'build/page/Wren × FM-1.html')), out = process.argv[3] || path.join(__dirname, 'results.md');
const rows = [];
let browser, errors = [];
async function open(o = {}) {
  const c = await browser.newContext(Object.assign({viewport: {width: 1280, height: 900}}, o.context));
  const p = await c.newPage();
  p.on('pageerror', e => errors.push(e.message));
  await p.clock.install();
  if (o.init) await p.addInitScript(o.init);
  await p.goto(url.pathToFileURL(file).href + (o.hash === undefined ? '#play' : o.hash));
  await p.waitForFunction('typeof STEPS !== "undefined" && document.querySelectorAll("#moves details").length > 0');
  await p.clock.runFor(100);
  return p;
}
async function test(line, does, expect, run) {
  let bad;
  try { bad = await run(); } catch (e) { bad = e.message.split('\n')[0]; }
  bad = Array.isArray(bad) ? bad.join('; ') : bad;
  rows.push({line, does, expect, result: bad ? 'FAIL' : 'pass', bad});
  console.log((bad ? 'FAIL ' : 'pass ') + line + ' ' + does + (bad ? ' :: ' + bad.slice(0, 300) : ''));
}
const unit = (line, does, expect) => rows.push({line, does, expect, result: 'not tested', bad: 'needs a real FM-1'});
/* What the drawing shows now, read off the page and not from the player's own state. */
const seen = p => p.evaluate(() => {
  const q = s => [...document.querySelectorAll(s)], href = document.getElementById('scr').getAttribute('href');
  const card = q('#ov > .do').find(g => getComputedStyle(g).visibility === 'visible');
  return {away: document.getElementById('fp').classList.contains('away'), said: card ? [...card.querySelectorAll('.say')].map(t => t.textContent).join(' ') : '', down: q('#fpFig .c.down').length, open: q('#moves details').filter(d => d.open).map(d => d.querySelector('summary').textContent), marks: q('#ov > .gs').length,
    go: q('#ov > .gs.go').map(g => g.querySelector(':scope > text').textContent), used: q('#fpFig .c.on').map(g => g.dataset.c), lit: q('#fpFig .c.open').map(g => g.dataset.c), left: q('#fpFig .c.open.left').map(g => g.dataset.c),
    also: q('#fpFig .c.fxk').length, boxes: q('#boxes > *').length, cap: document.getElementById('fpCap').textContent, screen: Object.keys(SHOTS).filter(k => SHOTS[k] === href)[0]};
});
const items = p => p.evaluate(() => [...document.querySelectorAll('#moves details')].map((d, i) => ({i, name: d.querySelector('summary').textContent, step: d.dataset.step === undefined ? null : +d.dataset.step})));
const openIt = async (p, i) => { if (!await p.evaluate(i => document.querySelectorAll('#moves details')[i].open, i)) await press(p, i); };
const press = async (p, i) => { await p.evaluate(i => document.querySelectorAll('#moves summary')[i].click(), i); await p.clock.runFor(30); await p.waitForTimeout(40); };
const atRest = s => [s.marks && s.marks + ' numbers', s.lit.length && 'lit ' + s.lit, s.used.length && 'marked ' + s.used, s.also && 'dashed keys', s.away && 'a card is up', s.down && 'a button is down', s.boxes && 'a white box', s.screen !== 'rows' && 'screen ' + s.screen,
  s.cap !== 'ROWS · Wren on the FM-1\'s screen' && 'says "' + s.cap + '"'].filter(Boolean);
async function rests(p) { const a = atRest(await seen(p)); if (a.length) return a; await p.clock.runFor(30000); return atRest(await seen(p)); }
/* Some moves leave the same screen, so a screen is judged by its picture, not its name. */
const looks = (p, name) => p.evaluate(n => !!SHOTS[n] && document.getElementById('scr').getAttribute('href') === SHOTS[n], name);
const plain = s => (s || '').replace(/<[^>]+>/g, '').replace(/&amp;/g, '&');
/* When each move lands: the page's own timing, as its comment gives it. */
const times = s => { let t = 0; return s.f.map((f, i) => { const quick = s.f.length <= 2 || i === 0 && ['home', 'edit', 'fx', 'arp'].includes(f.c), at = t; t += f.k === 'tap' ? 2600 : quick ? 1300 : 3750; return {at, land: at + (f.k === 'tap' ? 2000 : quick || s.slow ? 800 : 1400), end: t}; }); };
const steps = p => p.evaluate(() => STEPS);
async function playsFromStart(p, name) {
  const s = await seen(p), all = await items(p), it = all.find(x => x.name === name), st = (await steps(p))[it.step];
  return [s.open.join() !== name && 'open: ' + s.open, s.go.join() !== '1' && 'numbered ' + s.go, !await looks(p, st.start) && 'screen ' + s.screen, s.marks !== st.f.length && s.marks + ' numbers'].filter(Boolean);
}
/* The control and the way it's turned, as drawn and as listed, against what the firmware's code did to reach that screen. */
async function realMoves(p) {
  const real = fs.readFileSync(path.join(__dirname, 'moves.txt'), 'utf8').trim().split('\n== ').map(b => b.replace(/^== /, '').split('\n'));
  return p.evaluate(real => {
    const bad = [], verb = {press: 'Press', hold: 'Hold', turn: 'Turn', left: 'Turn left', tap: 'Tap 4 times'};
    const page = STEPS.map((s, n) => { const d = document.querySelector('#moves [data-step="' + n + '"]'), li = [...d.querySelectorAll('.do li')], name = d.querySelector('summary').textContent;
      s.f.forEach((f, i) => { if (f.k === 'do') return; const says = li[i].querySelector('span').textContent + ' ' + li[i].querySelector('em').firstChild.textContent.trim(); if (says !== verb[f.k] + ' ' + nameOf(f.c)) bad.push(name + ': listed as ' + says); });
      return [name, s.start + ' start', ...s.f.filter(f => f.k !== 'do').map(f => f.img + ' ' + f.c + ' ' + f.k)]; });
    if (page.length !== real.length) bad.push(page.length + ' items, ' + real.length + ' played by the firmware');
    page.forEach((s, n) => { const r = real[n] || []; for (let i = 0; i < Math.max(s.length, r.length); i++) if (s[i] !== r[i]) { bad.push(s[0] + ': the page has "' + s[i] + '", the firmware "' + r[i] + '"'); break; } });
    return bad;
  }, real);
}
/* Which way the arc on each turn points: its arrow ends right of the knob for clockwise. */
const arcs = p => p.evaluate(() => STEPS.flatMap((s, n) => { play(n); return s.f.map((f, i) => { if (!f.c || GEO[f.c][0] !== 'knob') return ''; const e = document.querySelectorAll('#ov > .gs')[i].querySelector('.arc'), end = e.getPointAtLength(e.getTotalLength()); return (end.x > GEO[f.c][1]) !== (f.k === 'turn') && s.cap + ' move ' + (i + 1); }).filter(Boolean); }));
const words = p => p.evaluate(() => ['# Play\'s words, read against the firmware (app/). script.js says how to change them.', document.querySelector('#p-play .lede').textContent, ...[...document.querySelectorAll('#moves > *')].flatMap(e => {
  if (!e.matches('details')) return ['', '== ' + e.textContent];
  const s = e.dataset.step === undefined ? null : STEPS[e.dataset.step], t = h => { const x = document.createElement('i'); x.innerHTML = h; return x.textContent; };
  return ['', e.querySelector('summary').textContent, ...[...e.querySelectorAll('p.mv, .rows li')].map(x => '  ' + x.textContent), ...(s ? ['  starts on ' + s.start + ': ' + t(s.cap), ...s.f.map((f, i) => '  ' + (i + 1) + ' ' + [...e.querySelectorAll('.do li')][i].textContent.slice(1) + (f.k === 'do' ? ' (' + f.pic + ')' : ' > ' + f.img) + ': ' + t(f.cap || s.cap) + ((f.box || []).length ? ' [' + f.box.map(b => b.join(' ')).join(', ') + ']' : ''))] : [])];
}), '', '== The screens, each by a sum of its picture', ...Object.keys(SHOTS).sort().map(n => { let h = 0; for (const c of SHOTS[n]) h = Math.imul(h, 31) + c.charCodeAt(0) | 0; return '  ' + n + ' ' + (h >>> 0).toString(16); })].join('\n') + '\n');
async function boxes(p) {
  return p.evaluate(async () => {
    const px = {}, bad = [];
    for (const n of Object.keys(SHOTS)) { const im = new Image(); im.src = SHOTS[n]; await im.decode(); const c = document.createElement('canvas'); c.width = c.height = 240; const x = c.getContext('2d'); x.drawImage(im, 0, 0); px[n] = new Uint32Array(x.getImageData(0, 0, 240, 240).data.buffer); }
    STEPS.forEach(s => { let was = s.start; s.f.forEach((f, j) => { (f.box || []).forEach(b => { let hit = false; for (let y = b[1]; y < b[1] + b[3]; y++) for (let x = b[0]; x < b[0] + b[2]; x++) hit = hit || px[was][y * 240 + x] !== px[f.img][y * 240 + x]; if (!hit) bad.push(s.cap + ' move ' + (j + 1) + ': nothing changed in ' + b); }); was = f.img || was; }); });
    return bad;
  });
}
async function everyMove(p, note) {
  const bad = [], all = (await items(p)).filter(x => x.step !== null), S = await steps(p);
  for (const it of all) {
    const s = S[it.step], T = times(s), open = (await seen(p)).open.includes(it.name);
    if (open) await press(p, it.i);
    await p.evaluate(i => document.querySelectorAll('#moves summary')[i].click(), it.i);
    await p.waitForFunction(n => playing === n, it.step, {polling: 20, timeout: 3000});
    const list = await p.evaluate(i => [...document.querySelectorAll('#moves details')[i].querySelectorAll('.do li')].map(l => l.querySelector('b').textContent + ' ' + (l.querySelector('em') ? l.querySelector('em').firstChild.textContent.trim() : l.querySelector('.say').textContent)), it.i);
    let now = 0;
    for (let i = 0; i < s.f.length; i++) {
      await p.clock.runFor(T[i].land + 50 - now); now = T[i].land + 50;
      const v = await seen(p), f = s.f[i], away = f.k === 'do', name = away ? f.t.join(' ') : await p.evaluate(c => nameOf(c), f.c), at = it.name + ', move ' + (i + 1) + ': ';
      if (v.go.join() !== String(i + 1)) bad.push(at + 'numbered ' + v.go);
      if (v.away !== away) bad.push(at + (away ? 'no card' : 'a card is up'));
      if (away ? v.said !== name : v.said) bad.push(at + 'the card says ' + v.said);
      if (!away && /turn|left|hold/.test(f.k) && !v.lit.includes(f.c)) bad.push(at + f.c + ' not lit');
      if (v.lit.some(c => c !== f.c && !s.f.slice(0, i).some(g => g.c === c && g.k === 'hold'))) bad.push(at + 'also lit ' + v.lit);
      if (v.cap !== plain(f.cap || s.cap)) bad.push(at + 'says ' + v.cap);
      if (f.img && !await looks(p, f.img)) bad.push(at + 'screen ' + v.screen);
      if (v.left.join() !== (f.k === 'left' ? f.c : '')) bad.push(at + 'the pointer swings the wrong way');
      if (v.boxes !== (f.box || []).length) bad.push(at + v.boxes + ' boxes');
      if (list[i] !== (i + 1) + ' ' + name) bad.push(at + 'listed as ' + list[i]);
    }
    const end = T[T.length - 1].end + 2400;
    await p.clock.runFor(end + 100 - now);
    const v = await seen(p);
    if (!await looks(p, s.start) || v.go.join() !== '1') bad.push(it.name + ' doesn\'t start over');
  }
  return bad;
}
const wide = p => p.evaluate(() => document.documentElement.scrollWidth > innerWidth ? 'scrolls sideways ' + document.documentElement.scrollWidth : '');
/* Scrolled down the whole step, every item's heading must at some point be on top where it's drawn, and big enough to press. */
const reachable = p => p.evaluate(async () => {
  const s = [...document.querySelectorAll('#moves summary')], got = new Set();
  for (let y = 0; y <= document.documentElement.scrollHeight; y += 40) {
    scrollTo(0, y);
    s.forEach((e, i) => { const r = e.getBoundingClientRect(), t = document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2); if (r.height >= 40 && t && e.contains(t)) got.add(i); });
  }
  return s.filter((_, i) => !got.has(i)).map(e => e.textContent + ' can\'t be reached');
});
/* From each item open, with the next pressed wherever it can sit on the window: its heading must stay on top, in view. */
async function headings(p) {
  const n = (await items(p)).length, bad = [];
  for (const [a, b] of [[0, 4], [3, 5], [8, 9], [14, 16], [21, 22], [21, 23], [16, 18], [22, 24], [5, 2]].filter(x => x[0] < n && x[1] < n)) {
    for (const where of [4, 60]) {
      await p.evaluate(([a]) => document.querySelectorAll('#moves details').forEach((d, i) => { d.open = i === a; }), [a]);
      await p.waitForTimeout(40);
      const ok = await p.evaluate(([b, where]) => {
        const e = document.querySelectorAll('#moves summary')[b], f = document.getElementById('fpFig'), over = () => { const x = f.getBoundingClientRect(), y = e.getBoundingClientRect(); return x.left < y.right && x.right > y.left ? Math.max(0, x.bottom) : 0; };
        for (let k = 0; k < 3; k++) scrollBy(0, e.getBoundingClientRect().top - over() - where);
        e.click(); return true;
      }, [b, where]);
      await p.waitForTimeout(60); await p.clock.runFor(20); await p.waitForTimeout(40);
      const hid = await p.evaluate(b => { const e = document.querySelectorAll('#moves summary')[b], r = e.getBoundingClientRect(), t = document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2); return !(t && e.contains(t)) && e.textContent + ' hidden at ' + Math.round(r.top); }, b);
      if (hid) bad.push(hid);
    }
  }
  return bad;
}
const wholeDrawing = p => p.evaluate(async () => {
  const f = document.querySelector('#fp'), n = document.querySelectorAll('#moves summary'), bad = [];
  const wait = () => new Promise(d => { const c = new MessageChannel(); let k = 0; c.port1.onmessage = () => ++k < 200 ? c.port2.postMessage(0) : d(); c.port2.postMessage(0); });
  scrollTo(0, 0); await wait();
  for (const e of n) {
    if (e.parentNode.open) { e.click(); await wait(); }
    e.scrollIntoView({block: 'nearest'}); e.click(); for (let k = 0; k < 4; k++) await wait();
    const r = f.getBoundingClientRect(), t = e.getBoundingClientRect();
    if (r.top < -1 || r.bottom > innerHeight + 1) bad.push(e.textContent + ': drawing at ' + Math.round(r.top) + ' to ' + Math.round(r.bottom));
    if (t.top < -1 || t.bottom > innerHeight + 1) bad.push(e.textContent + ': heading at ' + Math.round(t.top));
  }
  return bad.slice(0, 6);
});
const SIZES = [[320, 640], [375, 667], [390, 844], [667, 375], [844, 390], [932, 430], [768, 1024], [1024, 768], [1280, 720], [1600, 1000]];

(async () => {
  browser = await chromium.launch();
  let p = await open(), all = await items(p);
  if (keep) { fs.writeFileSync(path.join(__dirname, 'words.txt'), await words(p)); await browser.close(); return console.log('wrote words.txt'); }
  const lists = all.filter(x => x.step === null), moves = all.filter(x => x.step !== null), at = name => all.find(x => x.name === name).i;
  await test('S1', 'Open Play for the first time', '"' + moves[0].name + '" is open and playing, and nothing else is open', () => playsFromStart(p, moves[0].name));
  await test('S2', 'Open every item that has moves, one after another', 'Each closes the one before and plays from its start', async () => {
    const bad = []; for (const m of moves.slice(1)) { await p.clock.runFor(2100); await press(p, m.i); bad.push(...(await playsFromStart(p, m.name)).map(x => m.name + ': ' + x)); } return bad; });
  await test('S3', 'Watch every move of all ' + moves.length + ' items', 'The number, the lit control, the words, the FM-1\'s screen and the list agree at every move', async () => (await everyMove(p)).filter(x => !/start over/.test(x)));
  await test('S3', 'Hold every move to what the firmware\'s own code was sent to draw that screen (moves.txt)', 'The same control, turned the same way, in the drawing\'s data and in the list', () => realMoves(p));
  await test('S20', 'Count every time a button goes down, through one round of every item', 'As many as it\'s pressed: once a press or a hold, four for a tap, and long enough to see. A ring leaves once and stays gone, a knob swings once, and nothing blinks', async () => {
    const q = await open(), bad = []; let n = 0;
    for (let i = 0; i < (await steps(q)).length; i++) {
      const got = await q.evaluate(i => { play(i); window.__d = {}; if (window.__o) __o.disconnect();
        window.__o = new MutationObserver(m => m.forEach(r => { const c = r.target.dataset.c, now = r.target.classList.contains('down'), was = / down( |$)/.test(' ' + (r.oldValue || '')); if (now && !was) __d[c] = (__d[c] || 0) + 1; }));
        __o.observe(document.getElementById('fpFig'), {subtree: true, attributes: true, attributeOldValue: true, attributeFilter: ['class']});
        const want = {}; STEPS[i].f.forEach(f => { const m = {press: 1, hold: 1, tap: 4}[f.k]; if (m) want[f.c] = (want[f.c] || 0) + m; }); return want; }, i);
      const T = times((await steps(q))[i]);
      const ticks = {}; let gone = 0, swung = 0;
      for (let t = 0; t < T[T.length - 1].end + 100; t += 50) { await q.clock.runFor(50);
        const v = await q.evaluate(() => { const out = {bad: [], down: [], gone: 0, swung: 0}, runs = (e, most) => { const c = getComputedStyle(e); if (c.animationName === 'none') return 0; if (c.animationIterationCount !== '1' || !most) out.bad.push((e.getAttribute('class') || e.tagName) + ' runs ' + c.animationName + ' x ' + c.animationIterationCount); return 1; };
          document.querySelectorAll('#fpFig .c.on').forEach(g => { runs(g, 0); [...g.children].forEach(e => { const n = runs(e, e.matches('.ptr')); if (e.matches('.ptr')) out.swung += n; }); if (g.classList.contains('down')) out.down.push(g.dataset.c); });
          document.querySelectorAll('#ov > .gs .ring').forEach(r => { runs(r, 1); if (r.parentNode.matches('.sent:not(.hit)')) { out.gone++; if (getComputedStyle(r).opacity !== '0') out.bad.push('a ring is back after its press'); } }); return out; });
        bad.push(...v.bad.map(x => i + ': ' + x)); v.down.forEach(c => { ticks[c] = (ticks[c] || 0) + 1; }); gone += v.gone; swung += v.swung; }
      const S = (await steps(q))[i]; for (const c in got) if ((ticks[c] || 0) < 3 * got[c]) bad.push(i + ': ' + c + ' is down for ' + 50 * (ticks[c] || 0) + ' ms in ' + got[c] + ' presses');
      if (S.f.some(f => /press|tap/.test(f.k)) && !gone) bad.push(i + ': no ring ever left'); if (S.f.some(f => /turn|left/.test(f.k)) && !swung) bad.push(i + ': no knob swung');
      const d = await q.evaluate(() => __d), k = o => JSON.stringify(Object.entries(o).sort()); n += Object.keys(got).length; if (k(d) !== k(got)) bad.push(i + ': ' + k(d) + ' for ' + k(got)); }
    bad.splice(0, bad.length, ...new Set(bad)); if (n < 40) bad.push('only ' + n + ' buttons');
    bad.push(...await q.evaluate(() => [...document.styleSheets].flatMap(s => [...s.cssRules]).filter(r => /^(\.fp|#ov)/.test(r.selectorText || '') && /infinite/.test(r.cssText)).map(r => r.selectorText + ' never stops')));
    await q.context().close(); return bad; });
  await test('S3 S22', 'Watch the screen and the words as the last key of an item is let go, and as each card comes up', 'The screen shows no key held, as the next item starts, and the words under the drawing are the card\'s', async () => {
    const q = await open(), S = await steps(q), bad = []; let n = 0;
    for (let i = 0; i < S.length; i++) { const s = S[i], T = times(s); await q.evaluate(i => play(i), i); let now = 0;
      if (s.up) { n++; if (S[/^Record on a computer/.test(moves[i].name) ? i + 2 : i + 1].start !== s.up) bad.push(moves[i].name + ' ends on ' + s.up + ', which nothing starts on'); }
      for (let j = 0; j <= s.f.length; j++) { const t = (j < s.f.length ? T[j].at : T[j - 1].end) + 50; await q.clock.runFor(t - now); now = t; const f = s.f[j], was = s.f[j - 1];
        if (f && f.k === 'do' && (await seen(q)).cap !== plain(f.cap || s.cap)) bad.push(moves[i].name + ' ' + (j + 1) + ' has the last words up');
        if (s.up && was && was.k === 'hold' && (!f || f.k === 'do') && !await looks(q, s.up)) bad.push(moves[i].name + ' ' + (j + 1) + ' still shows the key held'); }
      if (s.slow && !s.up && s.f.some(f => f.k === 'hold' && (f.box || []).length)) bad.push(moves[i].name + ' lets go of a key and doesn\'t show it'); }
    await q.context().close(); return bad.concat(n !== 5 ? n + ' items let go' : []); });
  await test('S21', 'Measure every card\'s words and drawing on a computer\'s window and a phone\'s', 'They fit inside the card', async () => {
    const bad = []; let n = 0; for (const w of [1280, 390]) { const q = await open({context: {viewport: {width: w, height: 844}}});
      const r = await q.evaluate(() => { const out = []; let n = 0; STEPS.forEach((s, i) => { play(i); s.f.forEach((f, j) => { if (f.k !== 'do') return; n++; const g = document.querySelectorAll('#ov > .gs')[j], c = g.querySelector('.card').getBBox();
        const pic = [...g.querySelectorAll('.pic path')].map(e => e.getBBox()), say = [...g.querySelectorAll('.say')].map(e => e.getBBox());
        pic.concat(say).forEach(b => { if (b.x < c.x + 10 || b.x + b.width > c.x + c.width - 10 || b.y < c.y + 6 || b.y + b.height > c.y + c.height - 6) out.push('past the card: ' + f.t.join(' ')); });
        if (Math.max(...pic.map(b => b.y + b.height)) > Math.min(...say.map(b => b.y))) out.push('drawing under the words: ' + f.t.join(' ')); }); }); return {n, out}; }); n = r.n; bad.push(...r.out); await q.context().close(); }
    return bad.concat(n < 20 ? 'only ' + n + ' cards' : []); });
  await test('S22', 'Go down the list from a new install, keeping count of the arp, HOLD and the screen: each connection, then each recording, the take, and the arp\'s take', 'The arp is on where an item needs it and off where it doesn\'t, every take has chords in it, and the take plays with no key held and the arp off (moves.txt holds the screens)', async () => {
    const S = Object.fromEntries((await steps(p)).map((s, i) => [moves[i].name, s])), bad = [], order = moves.map(m => m.name), walk = [];
    for (const c of order.filter(n => /^Connect /.test(n))) for (const r of order.filter(n => /^Record on /.test(n))) walk.push(order.filter(n => (!/^Connect /.test(n) || n === c) && (!/^Record on /.test(n) || n === r)));
    if (walk.length !== 6) bad.push(walk.length + ' ways through');
    for (const w of walk) { let arp = false, hold = false, on = 'rows', taken = false, rec = false;
      for (const name of w) { let held = null, sent = 0; const say = m => bad.push(name + ': ' + m); if (/^Record|^Play the take/.test(name) && arp) say('starts with the arp on');
        for (const f of S[name].f) { if (f.k !== 'hold' && (S[name].slow || !/^b/.test(f.c))) held = null;
          if (f.c === 'home') on = 'rows'; if (f.c === 'edit') on = 'chord'; if (f.c === 'fx') on = 'feel';
          if (f.c === 'arp') { if (on === 'arp') { arp = !arp; if (/(^|-)off$/.test(f.img) === arp || /-on/.test(f.img) !== arp) say('ARP draws the wrong state'); } else on = 'arp'; }
          if (f.c === 'b11') hold = !hold; if (/^w/.test(f.c || '')) { held = f.c; if (rec) sent++; }
          if (f.k === 'do') { const t = f.t.join(' '); if (/Start recording|Hold rec/.test(t)) { rec = true; sent = 0; } if (/^Stop the app\. The|and stop the app|^Press stop on/.test(t)) { if (!rec || !sent) say('stops a take with nothing in it'); taken = rec; rec = false; }
            if (/the take and play it|take and play it/.test(t) && (arp || hold || held || !taken)) say('plays the take with Wren still sounding, or no take'); } } }
      if (arp || hold || rec || !taken) bad.push('ends with the arp ' + arp + ', HOLD ' + hold + ', recording ' + rec); }
    return [...new Set(bad)]; });
  await test('S9 S20', 'Leave Play midway through a press and on a card, open another item from a card, and turn a phone on one', 'No button stays down and no card stays up, and a turn doesn\'t stop it', async () => {
    const q = await open({context: {viewport: {width: 390, height: 844}}}), bad = [], left = async () => { const s = await seen(q); return s.down || s.away; }, i = n => all.find(x => x.name === n).i;
    await press(q, i('Play a chord')); await q.clock.runFor(750); if (!await left()) bad.push('no press seen'); await q.click('.step[data-go="start"]'); await q.click('.step[data-go="play"]'); if (await left()) bad.push('a button is still down');
    await press(q, i('Connect a computer')); await q.clock.runFor(300); if (!(await seen(q)).away) bad.push('no card'); await q.setViewportSize({width: 844, height: 390}); await q.clock.runFor(200); if ((await seen(q)).go.length !== 1) bad.push('stopped by the turn');
    await q.click('.step[data-go="start"]'); await q.clock.runFor(30000); if ((await seen(q)).go.length > 1) bad.push('it ran on while Play was hidden'); await q.click('.step[data-go="play"]'); await q.clock.runFor(300);
    await press(q, i('Every pattern')); if (await left()) bad.push('the card stayed'); await q.context().close(); return bad; });
  await test('S3', 'Look which way each turn\'s arrow points', 'Right for a turn, left for a left turn', async () => { const a = await arcs(p); await p.evaluate('playing = null; follow()'); return a; });
  await test('S3', 'Look inside every white box', 'Something changed there', () => boxes(p));
  await test('S3 S19', 'Compare every word, note and caption with the ones read against the firmware (words.txt)', 'No difference', async () => { const a = fs.readFileSync(path.join(__dirname, 'words.txt'), 'utf8').split('\n'), b = (await words(p)).split('\n'); return b.filter((x, i) => x !== a[i]).slice(0, 3).map(x => 'now "' + x + '"').concat(a.length !== b.length ? 'lines added or gone' : []); });
  await test('S4', 'Watch each item past its last move', 'It starts over', async () => (await everyMove(p)).filter(x => /start over/.test(x)));
  await test('S4', 'Leave one item playing for ten minutes', 'It still plays one move at a time, in order', async () => {
    await press(p, at('Suspend a chord')); const st = (await steps(p))[all[at('Suspend a chord')].step], T = times(st), loop = T[T.length - 1].end + 2400;
    await p.clock.runFor(loop * 25 + T[2].land + 20); const v = await seen(p); return v.go.join() !== '3' ? 'numbered ' + v.go : !await looks(p, st.f[2].img) ? 'screen ' + v.screen : ''; });
  await test('S6', 'With a move playing, open each of the ' + lists.length + ' items that have none', 'The move stops, and the drawing rests and stays at rest', async () => {
    const bad = []; for (const l of lists) for (const from of [moves[2], moves[14]]) { await openIt(p, from.i); await p.clock.runFor(2000); if (!(await seen(p)).go.length) bad.push('nothing was playing'); await press(p, l.i); bad.push(...(await rests(p)).map(x => l.name + ' after ' + from.name + ': ' + x)); } return bad; });
  await test('S6', 'From one of those, open an item with moves', 'It plays from its start', async () => { await press(p, lists[0].i); await press(p, moves[5].i); return playsFromStart(p, moves[5].name); });
  await test('S7', 'Close every item midway through a move', 'The drawing rests and stays at rest', async () => {
    const bad = []; for (const m of moves) { if (!(await seen(p)).open.includes(m.name)) await press(p, m.i); await p.clock.runFor(1700); await press(p, m.i); bad.push(...(await rests(p)).map(x => m.name + ': ' + x)); } return bad; });
  await test('S7', 'Close an item and open it again', 'It plays from its start', async () => { await press(p, moves[4].i); await p.clock.runFor(5000); await press(p, moves[4].i); await press(p, moves[4].i); return playsFromStart(p, moves[4].name); });
  await test('S8', 'Click all ' + all.length + ' items in a row without a pause, then one more', 'Only the last is open and playing', async () => {
    await p.evaluate(n => { const s = document.querySelectorAll('#moves summary'); s.forEach(e => e.click()); s[n].click(); }, moves[7].i); await p.waitForTimeout(100); const a = await playsFromStart(p, moves[7].name); await p.clock.runFor(60000);
    return a.concat((await seen(p)).open.length !== 1 ? 'more than one open' : [], (await seen(p)).go.length > 1 ? 'two moves at once' : []); });
  await test('S8', 'Click one item twenty times quickly', 'It ends closed and at rest', async () => { await press(p, lists[1].i); await p.evaluate(n => { for (let i = 0; i < 20; i++) document.querySelectorAll('#moves summary')[n].click(); }, moves[3].i); await p.waitForTimeout(100); return rests(p); });
  await test('S9', 'Leave Play midway for each other step, and come back', 'It stops, then plays the open item from its start', async () => {
    const bad = []; await press(p, moves[2].i);
    for (const s of ['start', 'backup', 'install', 'back']) { await p.clock.runFor(2500); await p.click('[data-go="' + s + '"]'); await p.waitForTimeout(30); if (await p.evaluate('playTimers.length')) bad.push('still running on ' + s); await p.click('.step[data-go="play"]'); await p.waitForTimeout(30); await p.clock.runFor(20); bad.push(...(await playsFromStart(p, moves[2].name)).map(x => s + ': ' + x)); } return bad; });
  await test('S9', 'Do the same with a text item open, then with nothing open', 'The drawing is at rest both times', async () => {
    const bad = []; await press(p, lists[2].i); await p.click('.step[data-go="start"]'); await p.click('.step[data-go="play"]'); bad.push(...await rests(p)); await press(p, lists[2].i); await p.click('.step[data-go="start"]'); await p.click('.step[data-go="play"]'); bad.push(...await rests(p)); return bad; });
  await test('S10', 'Reload midway, then arrive by link and from Welcome', 'Play starts as it does the first time', async () => {
    const bad = []; await press(p, moves[9].i); await p.reload(); await p.waitForTimeout(150); await p.clock.runFor(50); bad.push(...await playsFromStart(p, moves[0].name));
    const q = await open({hash: '#start'}); await q.click('.step[data-go="play"]'); await q.waitForTimeout(60); await q.clock.runFor(20); bad.push(...await playsFromStart(q, moves[0].name)); await q.context().close(); return bad; });
  await p.context().close();

  for (const [w, h] of SIZES) {
    const q = await open({context: {viewport: {width: w, height: h}, hasTouch: w < 1000, isMobile: w < 1000}}), size = w + ' x ' + h;
    await test('S11', 'Scroll all of Play at ' + size, 'Every item can be pressed, and nothing scrolls sideways', async () => [await wide(q), ...await reachable(q)].filter(Boolean));
    await test('S5', 'Open items from the top edge at ' + size, 'The heading you pressed stays in sight', () => headings(q));
    await test('S5', 'Open every item from the top down at ' + size, 'The whole drawing and the heading are in view each time', () => wholeDrawing(q));
    await q.context().close();
  }
  await test('S11', 'Turn a phone on its side and back while a move plays', 'It plays on, with every item reachable', async () => {
    const q = await open({context: {viewport: {width: 390, height: 844}}}), bad = []; await press(q, moves[3].i);
    for (const v of [[844, 390], [390, 844]]) { await q.setViewportSize({width: v[0], height: v[1]}); await q.clock.runFor(1500); if ((await seen(q)).go.length !== 1) bad.push('stopped'); bad.push(...await reachable(q)); } await q.context().close(); return bad; });
  await test('S11', 'On a phone, scroll on past the open item, then shrink and grow the window as an address bar does', 'You stay where you were', async () => {
    const q = await open({context: {viewport: {width: 390, height: 844}, hasTouch: true, isMobile: true}}), bad = []; await press(q, moves[3].i); await q.evaluate(() => scrollTo(0, document.body.scrollHeight - 1100)); await q.waitForTimeout(100);
    const was = await q.evaluate(() => { window.mid = [...document.querySelectorAll('#p-play summary')].find(e => e.getBoundingClientRect().top > 500); return [scrollY, mid.getBoundingClientRect().top]; });
    for (const h of [788, 844, 788]) { await q.setViewportSize({width: 390, height: h}); await q.clock.runFor(500); const n = await q.evaluate(() => mid.getBoundingClientRect().top); if (Math.abs(n - was[1]) > 24) bad.push(was[1] + ' to ' + n); } if (was[0] < 600) bad.push('never scrolled'); await q.context().close(); return bad; });
  await test('S12', 'Tab to an item, open it with Enter and with Space, then close it', 'It plays, then rests, with the focus on it in plain sight', async () => {
    const q = await open(), bad = []; await q.focus('#moves details:nth-of-type(6) summary'); const name = await q.evaluate(() => document.activeElement.textContent);
    for (const k of ['Enter', 'Space']) { await q.keyboard.press(k); await q.waitForTimeout(50); await q.clock.runFor(30); bad.push(...await playsFromStart(q, name)); await q.keyboard.press(k); await q.waitForTimeout(50); bad.push(...await rests(q)); }
    await q.keyboard.press('Tab'); if (await q.evaluate(() => { const e = document.activeElement, c = getComputedStyle(e); return e.tagName !== 'SUMMARY' || c.outlineStyle === 'none' && c.boxShadow === 'none'; })) bad.push('the focus can\'t be seen'); await q.context().close(); return bad; });
  await test('S13', 'Watch every move with Reduce Motion on', 'Every move is shown, and nothing pulses or swings', async () => {
    const q = await open({context: {reducedMotion: 'reduce'}}), bad = await everyMove(q); await press(q, moves[8].i); await q.clock.runFor(2200);
    bad.push(...await q.evaluate(() => [...document.querySelectorAll('#fpFig *')].filter(e => getComputedStyle(e).animationName !== 'none').map(e => e.getAttribute('class') + ' moves'))); await q.context().close(); return bad; });
  for (const [k, name] of [['', 'Paper'], ['neon', 'Neon'], ['phos', 'Phosphor']]) await test('S14', 'Measure Play\'s words in ' + name, 'Each stands out from its ground at least 4.5 to 1', async () => {
    const q = await open(); if (k) await q.evaluate(k => { document.documentElement.dataset.scheme = k; }, k); await press(q, moves[3].i); await q.clock.runFor(1500);
    const bad = await q.evaluate(() => {
      const c = document.createElement('canvas').getContext('2d', {willReadFrequently: true}), rgb = s => { c.clearRect(0, 0, 1, 1); c.fillStyle = s; c.fillRect(0, 0, 1, 1); return [...c.getImageData(0, 0, 1, 1).data]; };
      const L = v => { const [r, g, b] = v.map(x => (x /= 255) <= .03928 ? x / 12.92 : ((x + .055) / 1.055) ** 2.4); return .2126 * r + .7152 * g + .0722 * b; }, ratio = (a, b) => { const [x, y] = [L(a), L(b)].sort((m, n) => n - m); return (x + .05) / (y + .05); };
      const ground = e => { for (; e; e = e.parentElement) { const b = rgb(getComputedStyle(e).backgroundColor); if (b[3] === 255) return b; } return [255, 255, 255, 255]; };
      const words = [...document.querySelectorAll('#p-play *')].filter(e => e.getClientRects().length && !e.closest('[aria-hidden=true]') && [...e.childNodes].some(n => n.nodeType === 3 && n.data.trim()));
      const drawn = [...document.querySelectorAll('#fp .c text')].map(e => { const g = e.closest('.c'), r = g.querySelector('rect'), s = getComputedStyle(e); return [e.textContent, ratio(rgb(s.fill), g.classList.contains('open') && r ? rgb(getComputedStyle(r).fill) : ground(document.getElementById('p-play')))]; });
      return words.map(e => [e.textContent.trim().slice(0, 30), ratio(rgb(getComputedStyle(e).color), ground(e))]).concat(drawn).filter(x => x[1] < 4.5).map(x => x[0] + ' ' + x[1].toFixed(2)).slice(0, 8);
    }); await q.context().close(); return bad; });
  await test('S14', 'Ask to print from Neon and from Phosphor, then cancel', 'It prints in Paper, and the colors come back', async () => {
    const q = await open(), bad = []; for (const k of ['neon', 'phos']) { const v = await q.evaluate(k => { const h = document.documentElement, g = () => getComputedStyle(document.body).backgroundColor; delete h.dataset.scheme; const paper = g(); h.dataset.scheme = k; const own = g(); dispatchEvent(new Event('beforeprint')); const a = g(); dispatchEvent(new Event('afterprint')); return [own !== paper, a === paper, g() === own]; }, k); if (v.includes(false)) bad.push(k + ' ' + v); } await q.context().close(); return bad; });
  await test('S15', 'Hold the page\'s clock back for five minutes, as a hidden tab does, and let it go', 'One move is lit at a time, in order', async () => {
    const q = await open(); await press(q, moves[2].i); await q.clock.runFor(1500); await q.clock.fastForward(300000); await q.clock.runFor(200); const v = await seen(q), bad = v.go.length > 1 ? ['two at once'] : [];
    await q.clock.runFor(60000); const T = await seen(q); if (T.go.length > 1 || T.open.length !== 1) bad.push('lost its place'); await q.context().close(); return bad; });
  await test('S16', 'Count what Play asks of the browser\'s MIDI while every item is opened', 'Nothing', async () => {
    const q = await open({init: () => { window.asks = 0; Object.defineProperty(navigator, 'requestMIDIAccess', {value: () => { window.asks++; return Promise.reject(Error('no')); }}); }}); for (const x of all) { await press(q, x.i); await q.clock.runFor(1000); } const n = await q.evaluate('asks'); await q.context().close(); return n ? n + ' asks' : ''; });
  await test('S16', 'Redraw the page as a pulled cable does, midway through a move', 'The move plays on', async () => { const q = await open(); await press(q, moves[2].i); await q.clock.runFor(1500); const a = JSON.stringify(await seen(q)); await q.evaluate('unit = null; unplugged = true; render()'); const b = JSON.stringify(await seen(q)); await q.context().close(); return a === b ? '' : 'the drawing changed'; });
  await test('All', 'Watch for script errors through all of it', 'None', () => [...new Set(errors)]);
  unit('S17', 'Do every item on an FM-1, beside the page', 'Its screen matches the drawing after each move, and the sound does what the caption says');
  unit('S18', 'Follow each connection item with an OP-1 Field, an iPad and a computer', 'Each plays Wren\'s chords');
  unit('S23', 'Record a take in a music app and on the Field, then play it back', 'Four chords, as notes in the app and as sound on the tape, with Wren silent');
  await browser.close();

  const n = r => rows.filter(x => x.result === r).length, total = n('pass') + ' passed, ' + n('FAIL') + ' failed, ' + n('not tested') + ' not tested', html = fs.readFileSync(file, 'utf8'), stamp = (html.match(/built <?[^<]*?(\d{4}-\d\d-\d\d)[^<]*from ([0-9a-f]{7})/) || []);
  const cell = s => String(s).replace(/\|/g, '/').replace(/\s+/g, ' ');
  fs.writeFileSync(out, '# Play\'s test script and its results\n\n**' + total + '.** Page ' + (stamp[2] ? 'built ' + stamp[1] + ' from ' + stamp[2] : path.basename(file)) +
    '. The lines S1 to S23 are in `sequence.md`. "Not tested" means only a real FM-1 can show it.\n\n| # | Line | Do this | Expect | Result |\n| --- | --- | --- | --- | --- |\n' +
    rows.map((r, i) => '| ' + [i + 1, r.line, cell(r.does), cell(r.expect), r.result + (r.bad ? ': ' + cell(r.bad).slice(0, 300) : '')].join(' | ') + ' |').join('\n') + '\n');
  console.log(total);
  process.exit(n('FAIL') ? 1 : 0);
})().catch(e => { console.error(e); process.exit(2); });
