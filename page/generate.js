/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Wren x FM-1's page script: the steps, and the FM-1. What it runs, backing it up, installing Wren,
 * and the way back to M-VAVE's stock V15. It began as Frank x FM-1's page script, without Frank's
 * kits step and its notes to KB x FM-1 (settled 2026-11-22). Welcome and Play came 2026-12-28.
 *
 * Every transfer is M-VAVE's own code from sdk/, inlined unchanged and hash-checked by page/build.py:
 * FM1Web.Updater installs, exactly as M-VAVE's firmware page drives it (sdk/Update.html.in): a normal
 * connect, force only over stock V15, then install(). FM1Web.Library reads the kits and the project,
 * and FM1Samples checks what comes back. FM1Web.prepare checks the embedded firmware before the FM-1
 * is ever asked anything. One job runs at a time (busy). */
'use strict';
const $ = id => document.getElementById(id);
const esc = s => String(s).replace(/[&<>"']/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'}[c]));
/* M-VAVE's messages are Chinese at the source; FM1I18n (sdk/I18n.js) gives their own English. */
const tr = e => { const m = String(e && e.message || e); return globalThis.FM1I18n ? FM1I18n.t(m) : m; };
const sleep = ms => new Promise(r => setTimeout(r, ms));
const le32 = (p, at) => (p[at] | p[at + 1] << 8 | p[at + 2] << 16 | p[at + 3] << 24) >>> 0;
const STOCK = 'FM-1_015';
const V16 = 'FM-1_016';     // M-VAVE's newer stock firmware (2026-10-21), which lays the chip out its own way
const NAME = 'Wren × FM-1';

/* ---------------------------------------------------------------- the steps
   One step shows at a time, each opened by its tab, by Next in the rail or by The way back at the foot.
   Every tabbed step but Play has a tick, which lights Next in the app's color and counts in the cell after the tabs.
   The ticks live in this browser only (Claude's call, open to review). */
const PANELS = {start: 'p-start', play: 'p-play', backup: 'p-backup', install: 'p-install', back: 'p-back'};
const ORDER = ['start', 'backup', 'install', 'play'];
const TICKED = ['start', 'backup', 'install'];
const TAB = {start: 'Welcome', backup: 'Back up', install: 'Install', play: 'Play'};
let done = {}, current = null;
/* The step ticks belong to one firmware build, as on Frank x FM-1's page (2026-11-08): opened for a new
   release, the page starts on Welcome with every box clear, since a firmware change is when backing up
   matters. They're kept under a name of Wren's own, since Chrome gives every page opened from a file the
   same storage, Frank x FM-1's pages included (Claude's call, open to review). */
const TICKS = 'render-fm1-done-' + ((typeof FM1_FIRMWARE !== 'undefined' && FM1_FIRMWARE && FM1_FIRMWARE.package && FM1_FIRMWARE.package.build_id) || 'none');
try { done = JSON.parse(localStorage.getItem(TICKS) || '{}') || {}; } catch (_) { done = {}; }
function tick(step, value) {
  done[step] = value;
  try { localStorage.setItem(TICKS, JSON.stringify(done)); } catch (_) {}
  renderRail();
}
function renderRail() {
  document.querySelectorAll('[data-go]').forEach(b => {
    const k = b.dataset.go;
    if (k === current) b.setAttribute('aria-current', 'step'); else b.removeAttribute('aria-current');
    if (!b.classList.contains('step')) return;
    b.classList.toggle('done', !!done[k]);
    let sq = b.querySelector('.sq');
    if (done[k] && !sq) { sq = document.createElement('span'); sq.className = 'sq g'; sq.setAttribute('role', 'img'); sq.setAttribute('aria-label', 'done'); b.append(sq); }
    if (!done[k] && sq) sq.remove();
  });
  document.querySelectorAll('[data-done]').forEach(i => { i.checked = !!done[i.dataset.done]; });
  $('count').textContent = TICKED.filter(k => done[k]).length + '/' + TICKED.length;
  /* Next names the step after this one, and lights once this step's tick is checked; Play and The way
     back have none, so the cell is hatched. It ticks nothing itself. */
  const at = ORDER.indexOf(current), after = at >= 0 && at < ORDER.length - 1 ? ORDER[at + 1] : null, next = $('next');
  $('nx').classList.toggle('none', !after);
  next.disabled = !after;
  next.dataset.next = after || '';
  if (after) next.firstChild.textContent = 'Next: ' + TAB[after];
  next.classList.toggle('acc', !!after && !!done[current]);
  tabInView();
}
/* On a phone the tabs scroll sideways (generate.html, under 901 px): the current one is scrolled into view,
   clear of the fade, and the row fades at its right edge (.more) while there are tabs past it (punch list 12,
   2026-11-09). On a wider screen the row has no box of its own, so nothing scrolls. */
const tabs = document.querySelector('.top .steps');
const tabsMore = () => tabs.classList.toggle('more', tabs.scrollLeft + tabs.clientWidth < tabs.scrollWidth - 1);
function tabInView() {
  const at = tabs.querySelector('.step[aria-current]');
  if (at && tabs.scrollWidth > tabs.clientWidth) {
    const row = tabs.getBoundingClientRect(), tab = at.getBoundingClientRect(), fade = 32;
    if (tab.left < row.left) tabs.scrollLeft -= row.left - tab.left;
    else if (tab.right > row.right - fade) tabs.scrollLeft += tab.right - (row.right - fade);
  }
  tabsMore();
}
tabs.addEventListener('scroll', tabsMore, {passive: true});
window.addEventListener('resize', tabInView);
function go(step) {
  if (!PANELS[step]) step = 'start';
  const was = current;
  current = step;
  Object.entries(PANELS).forEach(([k, id]) => { $(id).hidden = k !== step; });
  renderRail();
  try { history.replaceState(null, '', '#' + step); } catch (_) {}
  if (step === 'play') playStart(); else if (was === 'play') playStop();
}
/* Next and The way back open their step from its top, with the focus on its headline for a keyboard. */
function show(step) {
  go(step);
  const panel = $(PANELS[step]), h = panel.querySelector('h1'), top = panel.getBoundingClientRect().top;
  if (top < 0 || top > innerHeight * .6) window.scrollTo(0, 0);
  h.tabIndex = -1;
  h.focus({preventScroll: true});
}
document.querySelectorAll('.step[data-go]').forEach(b => b.onclick = () => go(b.dataset.go));
document.querySelectorAll('.cta [data-go]').forEach(b => b.onclick = () => show(b.dataset.go));
$('next').onclick = () => { if ($('next').dataset.next) show($('next').dataset.next); };
window.addEventListener('hashchange', () => { const h = location.hash.slice(1); if (PANELS[h] && h !== current) go(h); });
document.querySelectorAll('[data-done]').forEach(i => i.onchange = () => tick(i.dataset.done, i.checked));
/* build.py's notices come as a roll-up of their own; inside the footer's, they open with it. */
document.querySelectorAll('.legal details').forEach(d => { d.open = true; });

/* ---------------------------------------------------------------- what can go wrong
   Every message M-VAVE's code on this page can raise, with what it means and what to do next, in the
   order the code meets them. page/test/generate.py holds this table to sdk/WebUpdate.js and sdk/Samples.js:
   a message they can raise here with no entry fails the test. A key ending in a colon or a space is a
   prefix, since M-VAVE adds a name or number after it. */
/* A write cut short: in its first part the FM-1 is still in its own firmware, in its second in update
   mode, and the page shows which once it connects. failed() puts in the step's own button. */
const RESUME = 'page:resume';
const RESUME_INSTALL = 'Keep this page open, plug the FM-1 back in if it came loose, and press Connect FM-1. If it says it\'s in update mode, Install Wren finishes the write. If not, install again.';
const RESUME_V15 = 'Keep this page open, plug the FM-1 back in if it came loose, and press Connect FM-1. If it says it\'s in update mode, Restore original V15 finishes the write. If not, restore again.';
const COPY = 'Nothing was sent to the FM-1. Build this page again. If it still fails, the copy you have isn\'t a whole Wren × FM-1 page.';
const AGAIN = 'Connect again and retry. Nothing on the FM-1 changed.';
const ADVICE = [
  ['page:no-midi', 'This browser can\'t talk to the FM-1.', 'Installing and backing up need Chrome on a Mac or PC.'],
  ['page:no-sysex', 'Chrome didn\'t allow the SysEx messages the FM-1 needs.', 'Allow MIDI for this page (the icon in the address bar), then connect again.'],
  ['page:denied', 'Chrome needs permission to talk to the FM-1.', 'Allow MIDI for this page (the icon in the address bar), then connect again.'],
  ['page:slow', 'Connecting took too long.', 'Check the USB cable, close other apps that use MIDI and unplug other MIDI devices, then connect again.'],
  ['page:insecure', 'This page has to be opened from an https:// address, or as a file on this computer, so Chrome can check its firmware.', 'Open it that way and try again.'],
  ['page:no-firmware', 'This page carries no firmware.', COPY],
  ['page:changed', 'The FM-1 reports something different from when it connected.', 'What it runs now is shown above. Check it, then try again.'],
  ['打开 MIDI 端口超时；请关闭其他 MIDI 软件或网页后重试。', 'Chrome couldn\'t open the FM-1\'s MIDI port in time.', 'Close other apps and browser tabs that use MIDI, M-VAVE\'s pages and the Frank × FM-1 pages included, then connect again.'],
  ['关闭 MIDI 端口超时；请重新插拔 USB 后连接。', 'Chrome couldn\'t close the FM-1\'s MIDI port.', 'Unplug the FM-1\'s USB cable, plug it back in, then connect again.'],
  ['MIDI 端口过多，请断开不相关设备后重试', 'Too many MIDI ports are connected for the page to find the FM-1 among them.', 'Unplug other MIDI devices, then connect again.'],
  ['检测到多台可能的升级设备，无法确认目标', 'More than one device answered, so the page can\'t tell which one is the FM-1.', 'Leave one FM-1 plugged in and nothing else that speaks MIDI, then connect again.'],
  ['浏览器未发现完整的 MIDI 输入和输出。请连接开机的 FM1 USB-MIDI 接口，再重新连接。', 'Chrome doesn\'t see the FM-1.', 'Plug it in with a USB cable that carries data (some only charge), switch it on, then connect again.'],
  ['已发现 MIDI 端口，但无法匹配 FM1 输入和输出。请查看连接详情，只保留目标 FM1 后重试。', 'Chrome sees MIDI ports, but none it can pair up as an FM-1.', 'Unplug other MIDI devices so only the FM-1 is left, then connect again.'],
  ['已找到 MIDI 端口，但设备未回复型号。请关闭其他 MIDI 软件和更新网页，重新开机并插拔 USB 后重试；强制烧录也需要设备先响应。', 'The FM-1\'s port is there, but the FM-1 didn\'t answer.', 'Close other MIDI apps and update pages, switch the FM-1 off and on, unplug and replug USB, then connect again.'],
  ['设备身份响应无效', 'The FM-1\'s reply about its firmware didn\'t make sense.', 'Switch it off and on, replug USB and connect again. If it keeps happening, its firmware doesn\'t speak M-VAVE\'s update protocol and this page can\'t update it.'],
  ['设备升级协议不匹配', 'This FM-1\'s firmware answers in an update protocol other than M-VAVE\'s.', 'This page can\'t update it. Return it to stock V15 with the tool its firmware came with.'],
  ['设备使用未知的升级程序', 'This FM-1\'s firmware reports an updater this page doesn\'t know.', 'This page can\'t update it. Return it to stock V15 with the tool its firmware came with.'],
  ['设备正在处理另一次升级', 'The FM-1 says it\'s busy with another update.', 'Close other update pages, switch the FM-1 off and on, then connect again.'],
  ['设备未响应；当前固件可能尚未支持网页更新', 'The FM-1 didn\'t answer in time.', 'Switch it off and on, replug USB, then connect again.'],
  ['USB 连接已断开', 'The USB connection dropped.', 'Plug the FM-1 back in and connect again.'],
  ['设备响应过多，已停止升级', 'The FM-1 sent more replies than expected, so the page stopped.', 'Let any other page or app that talks to the FM-1 finish, the Frank × FM-1 pages included, then try again.'],
  ['正在更新', 'An update is already running on this page.', 'Wait for it to finish.'],
  ['协议数据过长', 'The page built a message too long for the FM-1.', 'Nothing was sent. Reload the page and try again.'],
  ['文件协议参数无效', 'The page built a message the FM-1 can\'t take.', 'Nothing was sent. Reload the page and try again.'],
  ...['固件包长度无效', '固件身份无效', '固件包头校验失败', '芯片型号或包目录无效', '固件目录校验失败', '固件条目越界', '固件存储长度无效',
    '固件条目重叠', '固件内容校验失败：', '固件主镜像或升级程序格式不兼容', 'Flash 镜像无效', '升级程序缺失或无效', '原厂音色数据无效',
    '网页固件信息无效', '原厂固件校验失败', '固件配置无效', '网页内的固件 SHA-256 校验失败', '固件与升级程序不匹配']
    .map(k => [k, 'This page\'s copy of the firmware failed its own check.', COPY]),
  ['请先连接设备', 'The FM-1 isn\'t connected.', 'Connect it, then try again.'],
  ['强制烧录尚未确认', 'The page lost track of the first-install mode.', 'Connect again, then press Install Wren.'],
  ['请重新连接设备', 'The connection has to be made again.', 'Press Connect FM-1.'],
  ['设备已识别；请开启强制烧录并重新连接', 'This FM-1\'s firmware needs M-VAVE\'s force flash, which this page uses only over stock V15.', 'Go back to stock V15 first (The way back), then install Wren.'],
  ['设备身份已改变，请重新连接', 'The FM-1 reports different firmware from when it connected.', 'Connect again so the page can check what it runs.'],
  ['设备状态已改变，请重新连接', 'The FM-1\'s update state changed since it connected.', 'Connect again so the page can check what it runs.'],
  ['设备已经是这个版本', 'This FM-1 already runs this build.', 'There\'s nothing to install.'],
  ['设备拒绝此固件包', 'The FM-1 turned this firmware down before anything was written.', 'Nothing changed on the FM-1. Switch it off and on and try once more. If it refuses again, go back to stock V15 first (The way back), then install Wren.'],
  ['升级超过最长等待时间，尚未完成', 'The write took longer than M-VAVE\'s updater allows, and didn\'t finish.', RESUME],
  ['设备停止请求数据，升级未完成', 'The FM-1 stopped asking for data partway through.', RESUME],
  ['USB 意外断开；重新连接同一设备后用此网页重试', 'The USB connection dropped during the write.', RESUME],
  ['设备请求长度无效', 'The FM-1 asked for data that isn\'t in this firmware.', RESUME],
  ['设备的升级阶段不匹配', 'The FM-1 asked for data that isn\'t in this firmware.', RESUME],
  ['设备读取超出固件包范围', 'The FM-1 asked for data that isn\'t in this firmware.', RESUME],
  ['等待设备重连超时；请保留这个更新网页，重新连接同一台设备后重试', 'The FM-1 didn\'t come back after restarting.', RESUME],
  ['设备已重启，但固件版本校验不一致', 'The FM-1 restarted, but it doesn\'t report the firmware this page sent.', 'Connect again to see what it runs, and try once more. If it still doesn\'t match, go back to stock V15 (The way back).'],
  ['恢复音色需要原厂 V15', 'Putting the factory voices back needs the FM-1 on stock V15.', 'Connect again. If it runs V15, press Restore original V15 again to put the voices back.'],
  ['设备拒绝恢复原厂音色', 'The FM-1 turned the factory voices down.', 'V15 itself is on the FM-1. Connect again and press Restore original V15 to try the voices again.'],
  ['原厂音色恢复未完成；请重新连接原厂 V15 后重试', 'Not all of the factory voices went back.', 'V15 itself is on the FM-1. Connect again and press Restore original V15 to try the voices again.'],
  ['请只连接一台 FM1', 'More than one FM-1 is plugged in.', 'Leave one plugged in, then connect again.'],
  ['未找到支持项目库的 FM1 USB MIDI', 'Chrome doesn\'t see an FM-1 that can send its kits and project.', 'Plug it in and connect again. Stock V15 can\'t send them at all.'],
  ['当前固件未支持这个项目库', 'The firmware on this FM-1 doesn\'t offer M-VAVE\'s project library.', 'Only Wren, Frank and M-VAVE\'s Open firmware can send the kits and project.'],
  ['设备文件长度无效', 'The FM-1 reported a length the page doesn\'t expect.', AGAIN],
  ['设备扩展能力回复无效', 'The FM-1\'s reply about what its firmware supports didn\'t make sense.', AGAIN],
  ['请先连接项目库', 'The FM-1\'s project library isn\'t connected.', AGAIN],
  ['文件传输正在进行', 'Another transfer is still running.', 'Wait for it to finish.'],
  ['USB 已断开，当前操作未完成', 'The USB connection dropped before the transfer finished.', 'Plug the FM-1 back in and connect again. Nothing on the FM-1 changed.'],
  ['设备回复不完整', 'The FM-1\'s reply was cut short.', AGAIN],
  ['该项目槽为空', 'That project slot is empty.', 'There\'s nothing in it to save.'],
  ['旧采样库占用了扩展存储空间，请先备份并缩小采样库', 'An old sample bank overlaps storage the firmware needs.', 'Back up the kits, then write a smaller bank with KB × FM-1.'],
  ['内存不足，当前项目保持不变', 'The FM-1 ran short of memory. Its project is unchanged.', 'Switch it off and on, then connect again and retry.'],
  ['文件或参数无效，当前项目保持不变', 'The FM-1 turned the request down. Its project is unchanged.', AGAIN],
  ['设备操作失败：', 'The FM-1 reported an error.', AGAIN],
  ['设备未响应；请检查 USB 或固件是否支持项目库', 'The FM-1 didn\'t answer the project library.', 'Check USB and connect again. Stock V15 has no project library, so nothing can be read from it.'],
  ['文件片段不完整', 'Part of a file came back short.', AGAIN],
  ...['项目长度无效', '项目调音数据无效', '项目备份格式无效'].map(k => [k, 'The project the FM-1 sent doesn\'t check out.', AGAIN]),
  ...['采样库长度无效', '采样库格式无效', '采样库校验失败', '采样库保留字段无效', '采样槽 ', 'SEA5 数据块无效', '采样库包含多余数据']
    .map(k => [k, 'The kits read back don\'t pass their own check, so no file was saved.', 'Connect again and back up again.']),
  ['设备采样状态回复无效，未写入采样库', 'The FM-1\'s reply about its sample bank didn\'t make sense.', AGAIN],
  ['设备采样区信息不匹配，未写入采样库', 'The FM-1\'s reply about its sample bank didn\'t make sense.', AGAIN],
];
/* The updater's own phases, as M-VAVE's code names them. */
const PHASES = {
  '准备升级程序': 'Preparing the FM-1\'s updater',
  '等待升级设备重新连接': 'Waiting for the FM-1 to restart in update mode, where its screen stays dark',
  '写入固件': 'Writing the firmware. The FM-1\'s screen stays dark until it\'s done',
  '重启并核对新版本': 'The FM-1 is restarting, and the page is checking what it runs',
  '更新完成': 'Done',
  '正在恢复四个原厂音色库': 'Writing the 128 factory voices',
};
function adviceFor(e) {
  if (e && (e.name === 'SecurityError' || e.name === 'NotAllowedError')) return entry('page:denied');
  const m = String(e && e.message || e);
  const hit = ADVICE.find(([k]) => m === k || (/[：: ]$/.test(k) && m.startsWith(k)));
  return hit ? {what: hit[1], next: hit[2], source: m} : {what: tr(e) + '.', next: 'Connect again and retry. If it keeps happening, note the message above.', source: m, unknown: true};
}
const entry = key => { const a = ADVICE.find(([k]) => k === key); return {what: a[1], next: a[2], source: key}; };
const pageError = key => Error(key);

/* ---------------------------------------------------------------- the firmware this page carries
   page/build.py embeds the laptop's package as FM1_FIRMWARE; FM1Web.prepare checks it again here, the
   firmware and the stock V15 image both, before the Connect button is live. */
const FW = typeof FM1_FIRMWARE === 'undefined' ? null : FM1_FIRMWARE;     // a top-level const, not a window property
let pkg = null, stockPkg = null, fwError = null, stockError = null;
async function loadFirmware() {
  try {
    if (!FW || !FW.package) throw pageError('page:no-firmware');
    if (!window.isSecureContext || !globalThis.crypto || !crypto.subtle) throw pageError('page:insecure');
    pkg = await FM1Web.prepare(FW.package);
  } catch (e) { fwError = e; }
  try {
    if (FW && FW.package && FW.package.stock) stockPkg = await FM1Web.prepare(FW.package.stock);
    else throw pageError('page:no-firmware');
  } catch (e) { stockError = e; }
  render();
}

/* ---------------------------------------------------------------- the FM-1
   unit is what the FM-1 said it runs at the last connect, or null:
     stock    M-VAVE's stock V15 (FM-1_015), which needs M-VAVE's force flash for the first install
     update   firmware with M-VAVE's Open updater and another build: Open itself, Frank, or another
              build of Wren
     same     this page's build of Wren
     loader   update mode, waiting for the rest of a firmware write
     unknown  anything else, which this page doesn't install over */
let access = null, updater = null, library = null, unit = null, busy = false, writing = false;
let known = false;      // an FM-1 has been connected on this page
let port = null;        // the MIDI input a finished job last spoke through: its link is closed, but the unit is still there
let connecting = false, connectError = null, unplugged = false, abort = null;
const chrome152Mac = () => /Macintosh/.test(navigator.userAgent) && /Chrome\/152\./.test(navigator.userAgent);
/* Chrome on a Mac or PC: Web MIDI with SysEx. Firefox and phones are turned away, since only Chrome has
   flashed an FM-1 (Claude's call, open to review). */
const midiOk = () => !!navigator.requestMIDIAccess && /Chrome\//.test(navigator.userAgent) && !/Android|iPhone|iPad|iPod|Mobile/.test(navigator.userAgent);

/* What a connect found, whichever package and force it was made with: a forced connect calls stock
   V15 and anything without M-VAVE's capability reply "legacy", and only this page's build is "same". */
function classify(r) {
  const id = r.identity;
  if (r.resume) return {kind: 'loader', identity: id};
  if (r.legacy || r.migration) return {kind: id === STOCK ? 'stock' : 'unknown', identity: id};
  return {kind: pkg && r.current === pkg.build_id ? 'same' : 'update', identity: id, build: r.current};
}
const sameUnit = (a, b) => !!a && !!b && a.kind === b.kind && a.identity === b.identity && (a.build || '') === (b.build || '');
/* The page's Updater for a plain connect: Wren's package, or V15's when Wren's failed its check,
   so the way back still works from a page whose own firmware doesn't. */
const basis = () => pkg || stockPkg;
/* M-VAVE's updater, ota.bin, answers to its name as ota-FM-1_015, which is all WebUpdate.js waits for
   from it, or, as on the unit on 2026-10-27 updating Frank x FM-1 1.0 to 1.1 beta 1, as ota-FM1C_ and
   the first 16 hex digits of the build it was armed with, the name WebUpdate.js gives an Open loader.
   Frank's page then waited for the first name, timed out, and left the FM-1 in update mode until it was
   unplugged. The pinned file stays as it is (sdk/manifest.json); each Updater this page makes for its own
   package takes either name, waiting for update mode and connecting to it to finish a write. This is
   Frank x FM-1's fix, carried over unchanged. */
function updaterFor(a, p, status) {
  const u = new FM1Web.Updater(a, p, status);
  const tagged = p && p.build_id ? 'ota-FM1C_' + p.build_id.slice(0, 16) : null;
  if (!tagged || tagged === p.loaderIdentity) return u;
  const waitFor = u.waitFor.bind(u), connect = u.connect.bind(u);
  u.waitFor = async function (identity, legacyLoader = false) {
    if (identity !== p.loaderIdentity || legacyLoader) return waitFor(identity, legacyLoader);
    const end = Date.now() + this.timing.reconnect;
    while (Date.now() < end) {
      let device = null;
      try { device = await this.discover(this.force); }
      catch (e) { if (e.code === 'AMBIGUOUS') throw e; }
      if (device) {
        if (device.identity === identity || device.identity === tagged) { this.link = device.link; this.identity = device.identity; return; }
        await device.link.close();
      }
      await new Promise(done => setTimeout(done, this.timing.settle));
    }
    throw new Error('等待设备重连超时；请保留这个更新网页，重新连接同一台设备后重试');   // M-VAVE's own words, so adviceFor knows them
  };
  u.connect = async function (options) {
    const r = await connect(options);
    if (r && r.migration && r.identity === tagged) { this.mode = 'loader'; return {resume: true, identity: r.identity}; }
    return r;
  };
  return u;
}
async function midiAccess() {
  if (access) return access;
  if (!midiOk()) throw pageError('page:no-midi');
  const a = await navigator.requestMIDIAccess({sysex: true});
  if (!a.sysexEnabled) throw pageError('page:no-sysex');
  a.addEventListener('statechange', () => setTimeout(portsChanged, 50));
  return (access = a);
}
/* M-VAVE's page gives a connect 12 s, and clears the link's signal once it holds, so a later timer can't
   stop a write (sdk/Update.html.in beginConnection and endConnection). Here the 12 s start once Chrome
   has granted MIDI, so reading its prompt doesn't use them up. */
async function linked(open) {
  const ctl = new AbortController(), timer = setTimeout(() => ctl.abort(pageError('page:slow')), 12000);
  try {
    const result = await open(ctl.signal);
    return result;
  } finally { clearTimeout(timer); }
}
async function release() {
  const u = updater, l = library;
  updater = library = null;
  await Promise.allSettled([u && u.disconnect(), l && l.disconnect()]);
}
/* A link is let go once its ports report disconnected, never in the middle of a job, whose own error
   says what happened; each job looks again when it ends. */
function portsChanged() {
  if (busy) return;
  const lost = x => x && x.link && x.link.lost;
  if (lost(updater) || lost(library) || unit && !updater && !library && port && port.state === 'disconnected') {
    release();
    unit = null; port = null; unplugged = true;
  }
  render();
}
async function connect() {
  if (busy || !basis()) return;
  connectError = null; unplugged = false;
  if (chrome152Mac()) {
    await release(); unit = null;
    connectError = {what: 'Chrome needs an update.', next: 'Chrome 152 on a Mac garbles messages to the FM-1. Update Chrome, then connect.'};
    return render();
  }
  const kept = unit;
  busy = connecting = true; unit = null; render();
  try {
    await release();
    const a = await midiAccess();
    const u = updaterFor(a, basis(), () => {});
    let r;
    try { r = await linked(signal => u.connect({force: false, signal})); }
    catch (e) { e.diagnostics = u.diagnostics; throw e; }
    if (u.link) u.link.signal = undefined;
    updater = u; unit = classify(r);
    if (known && !sameUnit(kept, unit)) { if (unit.kind === 'loader') newJob(); else newUnit(); }
    known = true; port = u.link && u.link.input;
    if (unit.kind !== 'loader') { fromStock(false); finishV15(false); }
    ticksFit();
    showing = null; colorNote = '';
    if (unit.kind === 'same') { try { showing = (await (await useLibrary()).query(24))[0]; } catch (_) {} }
  } catch (e) { unit = null; connectError = withDetails(adviceFor(e), e); }
  finally { busy = connecting = false; portsChanged(); }
}
function withDetails(a, e) {
  const d = e && e.diagnostics;
  if (d && (d.inputs || d.outputs)) a.details = 'Chrome sees MIDI in: ' + (d.inputs.join(', ') || 'none') + '; MIDI out: ' + (d.outputs.join(', ') || 'none') + '.';
  return a;
}
/* The project library, for the backups: the updater's link is let go first, as M-VAVE's page does when it
   switches between them.
   Every page's MIDI link hears every reply the FM-1 sends, another page's included (Frank x FM-1's or
   KB x FM-1's, or M-VAVE's). M-VAVE's Link (sdk/WebUpdate.js) keeps up to 32 it hasn't read, and one
   more sets an error, FLOOD, that every later read throws, since its own code never clears it. The library
   link this page keeps after a backup sits unread, so while another page talks to the FM-1 it fills, and the
   next backup here would stop at once (found on Frank x FM-1's page, punch list item 1, 2026-11-09). So
   before each transfer on a link it kept, the page empties that link's queue and its error (calm): what
   piled up there was another page's. If a transfer still meets FLOOD, replies came faster than it read
   them, so the page connects the library again, once, and runs the transfer again from its start; each one
   only reads. The link stays open between transfers, since its ports are how the page sees an unplug. */
const FLOOD = '设备响应过多，已停止升级';      // M-VAVE's own words, so adviceFor knows them
function calm(link) { link.queue.length = 0; link.error = null; }
async function useLibrary(fresh) {
  if (!fresh && library && library.link && !library.link.lost) { calm(library.link); return library; }
  await release();
  const l = new FM1Web.Library(await midiAccess());
  await linked(signal => l.connect({signal}));
  if (l.link) l.link.signal = undefined;
  return (library = l);
}
async function withLibrary(job) {
  try { return await job(await useLibrary()); }
  catch (e) {
    if (String(e && e.message) !== FLOOD) throw e;
    return job(await useLibrary(true));
  }
}

/* ---------------------------------------------------------------- one job's messages
   Each job shows in its own step: b the backups, i the install, r the way back. While it runs, its button
   fills in the app's color and its caption names what it's doing (JOB); when it ends, the caption goes back
   to what the FM-1 runs, and what happened stays in the box under it: Err for what went wrong and what to
   do next, Done for a write that finished. */
const JOB = {b: null, i: null, r: null};
const BUTTON = {i: 'install', r: 'restore'};
function fill(button, value, label) {
  const b = $(button);
  b.classList.add('reading');
  b.style.setProperty('--p', Math.max(0, Math.min(100, value || 0)) + '%');
  b.querySelector('span').textContent = label;
}
function unfill(button) { const b = $(button); b.classList.remove('reading'); b.style.removeProperty('--p'); }
/* M-VAVE's updater phases, short on the button, whole in the caption. */
const PHASE_SHORT = {'准备升级程序': 'Preparing', '等待升级设备重新连接': 'Restarting', '写入固件': 'Writing',
  '重启并核对新版本': 'Restarting', '更新完成': 'Done', '正在恢复四个原厂音色库': 'Voices'};
function working(area, short, text, value) {
  JOB[area] = [short, text];
  fill(BUTTON[area], value, short + (value > 0 && value < 100 ? ' · ' + value + '%' : ''));
  render();
}
function phase(area, text, value) {
  working(area, PHASE_SHORT[text] || 'Writing', (PHASES[text] || tr(text)) + '. Keep USB and power connected until the page says it\'s done', value);
}
function idle(area) { JOB[area] = null; if (BUTTON[area]) unfill(BUTTON[area]); }
function clearArea(area) {
  $(area + 'Err').hidden = true; $(area + 'Err').innerHTML = '';
  const g = $(area + 'Done'); if (g) { g.hidden = true; g.innerHTML = ''; }
}
function failed(area, e) {
  const a = e && e.what ? e : adviceFor(e), box = $(area + 'Err'), next = a.next === RESUME ? (area === 'r' ? RESUME_V15 : RESUME_INSTALL) : a.next;
  box.innerHTML = '<b>' + esc(a.what) + '</b> ' + esc(next) + (a.unknown || a.details ? '<small>' + esc(a.details || a.source) + '</small>' : '');
  box.hidden = false;
}
/* A result box answers for the FM-1 it was about: another job, or another connect, takes both steps' down, and the
   backup ticks and files with them unless the FM-1 is waiting in update mode for the rest of a write. Two FM-1s
   answer alike, so the page can't tell a second one from the first plugged in again. */
function newJob() { clearArea('i'); clearArea('r'); }
function untick() { $('iBacked').checked = $('rBacked').checked = false; }
function newUnit() {
  newJob(); untick(); clearArea('b'); bNote = null; line('sKits', ''); line('sProj', '');
  $('bFig').querySelectorAll('.sheet').forEach(x => x.classList.remove('saved'));
  if (done.backup) tick('backup', false);
}
/* The FM-1 a job found isn't the one its question named. */
function changedTo(now) { unit = now; if (now.kind !== 'loader') newUnit(); ticksFit(); }
/* The Install tick holds only while the connected FM-1 runs this build. */
function ticksFit() { if (done.install && unit.kind !== 'same') tick('install', false); }
/* An install over stock that was cut off is still a first install when it's finished from update mode, after a
   reload too. */
const OVER = 'wren-fm1-over-stock';
let overStock = false;
try { overStock = sessionStorage.getItem(OVER) === '1'; } catch (_) {}
function fromStock(on) { overStock = on; try { if (on) sessionStorage.setItem(OVER, '1'); else sessionStorage.removeItem(OVER); } catch (_) {} }
/* A restore begun over firmware this page won't install over (V16, or someone else's) and cut off: that firmware
   is still there, so only Restore original V15 may finish the write. Kept over a reload, as the one above. Frank
   x FM-1's page had it first. */
const CUT = 'wren-fm1-finish-v15';
let v15Cut = false;
try { v15Cut = sessionStorage.getItem(CUT) === '1'; } catch (_) {}
function finishV15(on) { v15Cut = on; try { if (on) sessionStorage.setItem(CUT, '1'); else sessionStorage.removeItem(CUT); } catch (_) {} }
function good(area, html) { const g = $(area + 'Done'); g.innerHTML = html; g.hidden = false; }
function caption(id, label, text, ok) {
  $(id).innerHTML = (ok ? '<span class="sq g" role="img" aria-label="done"></span>' : '') + esc(label) + ' · <b>' + esc(text) + '</b>';
}
/* A confirmation answers for the unit it was asked about and nothing else. One is open at a time, in place
   of the step's own button; it closes the moment the page's view of the FM-1 changes (render), and Yes
   looks again before it runs: the job then connects afresh and writes only if the FM-1 still says what the
   question named. The question is "Ready for Wren x FM-1?" and nothing more (Frank x FM-1's, settled
   2026-11-08). */
const asked = {i: null, r: null};
function closeConfirms() {
  for (const area of ['i', 'r']) { asked[area] = null; $(area + 'Confirm').hidden = true; $(area + 'Confirm').innerHTML = ''; }
}
function confirmBox(area, title, body, yes, ready, run) {
  closeConfirms();
  const c = $(area + 'Confirm');
  c.innerHTML = '<h3>' + esc(title) + '</h3>' + body.map(p => '<p>' + esc(p) + '</p>').join('') +
    '<div class="btns"><button class="btn sm" type="button" id="' + area + 'Yes"><span>' + esc(yes) + '</span><i aria-hidden="true">&#x2192;</i></button>' +
    '<button class="btn sm line solo" type="button" id="' + area + 'No"><span>Cancel</span></button></div>';
  c.hidden = false;
  asked[area] = unit;
  render();
  $(area + 'No').onclick = () => { closeConfirms(); render(); $(BUTTON[area]).focus({preventScroll: true}); };
  $(area + 'Yes').onclick = () => {
    const about = asked[area];
    closeConfirms();
    if (about !== unit || !ready()) return render();
    run(about);
  };
  c.onkeydown = e => { if (e.key === 'Escape') $(area + 'No').click(); };
  $(area + 'No').focus({preventScroll: true});
}

/* ---------------------------------------------------------------- files out
   A download can't report whether it was kept, so the page says it was handed to the browser. */
function deliver(name, bytes) {
  const url = URL.createObjectURL(new Blob([bytes], {type: 'application/octet-stream'})), a = document.createElement('a');
  a.href = url; a.download = name;
  document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1500);
}
function stamp() { const d = new Date(), z = n => String(n).padStart(2, '0'); return d.getFullYear() + '-' + z(d.getMonth() + 1) + '-' + z(d.getDate()) + ' ' + z(d.getHours()) + z(d.getMinutes()); }
const fileSafe = s => String(s).replace(/[\/\\:*?"<>|\x00-\x1f]+/g, '_').trim();

/* ---------------------------------------------------------------- back up
   The kits: the whole sample bank, byte for byte, never parsed into one kit and written out again.
   Command 11 reports kit 1 (what M-VAVE's tools read as the bank); command 23, Frank's and Wren's,
   reports the whole bank, and firmware without it (M-VAVE's Open, Frank before several kits) holds one
   kit, which is then the whole bank. Every kit in it is held to its own CRC, and the index after kit 1 to its
   own (app/samples.c), before the file is handed over. Each file's line sits under its button, and the
   picture marks a file saved. */
async function bankState(lib) {
  let info, state;
  for (let i = 0; i < 12; i++) {
    info = await lib.query(11); state = FM1Samples.status(info);
    if (state !== 1 && state !== 3) break;     // 1 checking its bank, 3 writing one
    await sleep(500);
  }
  if (state !== 2) return {state};
  const first = le32(info, 1);
  let x;
  try { x = await lib.query(23); }
  catch (e) { if (e.deviceCode !== 71) throw e; return {state, first, total: first, kits: 1}; }    // 71: no such command here
  if (x.length !== 8) throw Error('设备采样区信息不匹配，未写入采样库');
  return x[0] === 2 ? {state, first, total: le32(x, 1), kits: x[5]} : {state: x[0]};
}
function verifyBank(data, first) {
  FM1Samples.read(data.slice(0, first));
  if (data.length === first) return 1;
  const fail = () => { throw Error('采样库格式无效'); };
  if (data.length < first + 288) fail();
  const v = new DataView(data.buffer, data.byteOffset), head = new DataView(data.buffer, data.byteOffset + first, 288);
  if (head.getUint32(0, true) !== 0x4c314d46 || head.getUint32(4, true) !== 1 || head.getUint32(8, true) !== data.length ||
      head.getUint32(16, true) !== v.getUint32(12, true)) fail();
  const kits = head.getUint32(20, true), index = data.slice(first, first + 288);
  index.fill(0, 12, 16);
  if (kits < 1 || kits > 16 || FM1Web.crc32(index) !== head.getUint32(12, true) || head.getUint32(32, true) !== 0) fail();
  let at = first + 288;
  for (let k = 1; k < kits; k++) {
    if (head.getUint32(32 + k * 16, true) !== at || at + 512 > data.length) fail();
    const bytes = v.getUint32(at + 8, true);
    if (bytes > data.length - at) fail();
    FM1Samples.read(data.slice(at, at + bytes));
    at += bytes;
  }
  if (at !== data.length) fail();
  return kits;
}
/* One file's line under its button: what came of it, a green square when a file was saved. */
function line(id, text, saved, label) {
  $(id).innerHTML = text ? (saved ? '<span class="sq g" role="img" aria-label="saved"></span>' : '') + (label ? '<b>' + esc(label) + '</b>' : '') + '<span>' + esc(text) + '</span>' : '';
}
let bNote = null;     // what the last backup handed over, for the caption: [label, text]
async function backupKits() {
  if (busy || !canBackup()) return;
  busy = true; clearArea('b'); bNote = null; line('sKits', ''); $('bFig').querySelector('.sheet.k').classList.remove('saved');
  abort = new AbortController();
  JOB.b = ['Reading', 'The FM-1\'s kits. Keep it plugged in'];
  $('bFig').classList.add('rk'); fill('backupKits', 0, 'Reading'); render();
  try {
    const {bank, data, canceled} = await withLibrary(async lib => {
      const bank = await bankState(lib);
      if (bank.state !== 2) return {bank};
      if (bank.first < 512 || bank.total < bank.first || bank.total > 466944) throw Error('设备采样区信息不匹配，未写入采样库');
      const data = new Uint8Array(bank.total);
      for (let at = 0; at < bank.total; at += 64) {
        if (abort.signal.aborted) return {bank, canceled: true};
        const n = Math.min(64, bank.total - at), part = await lib.query(15, [at & 255, (at >>> 8) & 255, (at >>> 16) & 255, at >>> 24, n]);
        if (part.length !== n) throw Error('文件片段不完整');
        data.set(part, at);
        const pc = Math.floor((at + n) * 100 / bank.total);
        fill('backupKits', (at + n) * 100 / bank.total, 'Reading · ' + pc + '%');
      }
      return {bank, data};
    });
    if (bank.state === 0) return line('sKits', 'The FM-1 has no kit yet, so there\'s nothing in its sample bank to save.');
    if (bank.state === 4) return line('sKits', 'Its sample bank fails its own check, so there\'s nothing readable to save.');
    if (bank.state !== 2) return line('sKits', 'The FM-1 is still busy with its sample bank. Wait a moment and try again.');
    if (canceled) return line('sKits', 'Canceled. Nothing was saved, and the FM-1 wasn\'t changed.');
    /* "FM-1 kits backup", the name KB x FM-1 gives the same file (punch list 12, 2026-11-09). */
    const kits = verifyBank(data, bank.first), name = 'FM-1 kits backup ' + stamp() + '.fm1s';
    deliver(name, data);
    line('sKits', name, true, kits + (kits === 1 ? ' kit' : ' kits'));
    $('sKits').title = data.length.toLocaleString('en-US') + ' bytes, each kit checked against its own CRC';
    $('bFig').querySelector('.sheet.k').classList.add('saved');
    bNote = ['Downloaded', 'Each kit checked against its own CRC. Check the file arrived in your downloads'];
  } catch (e) { line('sKits', ''); failed('b', e); }
  finally { busy = false; abort = null; JOB.b = null; unfill('backupKits'); $('bFig').classList.remove('rk'); portsChanged(); }
}
async function backupProject() {
  if (busy || !canBackup()) return;
  busy = true; clearArea('b'); bNote = null; line('sProj', ''); $('bFig').querySelector('.sheet.p').classList.remove('saved');
  JOB.b = ['Reading', 'The FM-1\'s project'];
  $('bFig').classList.add('rp'); fill('backupProject', 0, 'Reading'); render();
  try {
    const payload = await withLibrary(lib => lib.download(0));
    const file = FM1Web.projectFile(payload), title = fileSafe(String.fromCharCode(...payload.slice(3836, 3848)).replace(/\0.*$/s, '').trim());
    const name = 'FM-1 project ' + (title ? title + ' ' : '') + stamp() + '.fm1';
    deliver(name, file);
    line('sProj', name, true);
    $('bFig').querySelector('.sheet.p').classList.add('saved');
    bNote = ['Downloaded', 'Check the file arrived in your downloads'];
  } catch (e) { line('sProj', ''); failed('b', e); }
  finally { busy = false; JOB.b = null; unfill('backupProject'); $('bFig').classList.remove('rp'); portsChanged(); }
}
const canBackup = () => !!unit && (unit.kind === 'same' || unit.kind === 'update');

/* ---------------------------------------------------------------- install
   As M-VAVE's page does it: Updater.connect, then install(). A stock V15 unit is connected again with
   force, M-VAVE's route for its own Open firmware over stock (the first install, as beta 1
   went on 2026-10-23); everything else is a normal connect. The FM-1 is connected again right before the
   write, since a backup may have taken its ports since, and it must say exactly what the confirmation
   named (kind, identity and build), so the write goes where the question said. What force flashing risks
   is in Over stock V15, and the caption names the force flash before the question is asked. */
const canInstall = () => !busy && !!pkg && !!unit && ['stock', 'update', 'loader'].includes(unit.kind) && !(unit.kind === 'loader' && v15Cut) && $('iBacked').checked;
function askInstall() {
  if (!canInstall()) return;
  confirmBox('i', 'Ready for ' + NAME + '?', unit.kind === 'loader' ? ['Go on only if it was Wren\'s install or update that stopped. After anything else, restore V15 on The way back first.'] : [], unit.kind === 'update' ? 'Update' : 'Install', canInstall, runInstall);
}
/* M-VAVE's page writes its own eight built-in samples after an update when the FM-1 reports no readable bank
   (FM1EnsureSamples, sdk/Update.html.in line 699), which takes the 2 MB simulator. This page leaves the sample
   area alone, as Wren does, and carries no simulator (Claude's call, as on Frank x FM-1's page). The done
   line names the release the FM-1 restarted on, which M-VAVE's install() has checked before it returns. */
/* While this page writes firmware, an install, an update, a resume or a restore, through the checks after it,
   it says so to Frank × FM-1's KB page in the same browser, which then sends the FM-1s nothing and
   waits: Frank's commissioning critic found KB asking an FM-1 who it was 2.4 s into a firmware write
   (2026-11-09), and with both units plugged in KB's unit 2 sits beside the unit this page writes. The note
   is Frank's page's own, kept here on the writing side only: fm1-writing in localStorage, which file pages
   share in Chrome, stamped every 10 s so a note 3 minutes old counts as left by a page that closed, and taken
   away in a finally or when this page closes. */
const WRITING = 'fm1-writing', WRITING_BEAT = 10000;
let beat = 0, noting = false;
function writingNote(what) {
  clearInterval(beat);
  noting = !!what;
  try {
    if (what) {
      const put = () => localStorage.setItem(WRITING, JSON.stringify({at: Date.now(), what}));
      put(); beat = setInterval(put, WRITING_BEAT);
    } else localStorage.removeItem(WRITING);
  } catch (_) {}
}
window.addEventListener('pagehide', () => { if (noting) writingNote(null); });
async function runInstall(about) {
  if (busy) return;
  busy = writing = true; newJob();
  writingNote('install');
  working('i', 'Checking', 'The page reads the FM-1 again before writing', 0);
  let ok = false;
  try {
    const force = about.kind === 'stock';
    await release();
    const a = await midiAccess();
    const u = updaterFor(a, pkg, (text, value) => { if (u.link) port = u.link.input; phase('i', text, value); });
    const r = await linked(signal => u.connect({force, signal}));
    if (u.link) u.link.signal = undefined;
    updater = u;
    const now = classify(r);
    if (!sameUnit(now, about)) { port = u.link && u.link.input; await release(); changedTo(now); throw pageError('page:changed'); }
    if (force) fromStock(true);
    await u.install({force});
    ok = true;
    unit = {kind: 'same', identity: pkg.product, build: pkg.build_id};
  } catch (e) {
    if (String(e && e.message) !== 'page:changed') unit = null;
    failed('i', e);
  } finally { updater = null; writing = false; if (!ok) writingNote(null); }
  if (ok) {
    tick('install', true);
    working('i', 'Checking', 'Wren is installed, and the FM-1 reports this build. Setting its screen color', 100);
    const color = await colorAfterInstall();
    fromStock(false);
    writingNote(null);
    untick();
    good('i', '<b>Installed</b> The FM-1 restarted on ' + esc(NAME + ' ' + RELEASE) + '.' + color);
  }
  idle('i');
  busy = false; portsChanged();
}

/* ---------------------------------------------------------------- the screen's colors
   The firmware holds every color set (app/palettes.h, which page/build.py reads into SETS: a name, then BG,
   LANE, BEAT, ROW, HEAD, INK, DIM, MAJ, MIN, DOM, SUS and AUG), and command 24 picks one by its
   place: no byte asks which shows, one byte sets it, and the FM-1 answers with the set and keeps it by
   itself. So the firmware file is the same for every color, and a new color needs no install.
     chosen   the set picked on this page, or null; it goes to the FM-1 once an install is checked
     showing  the set a connected FM-1 says it shows, or null when it hasn't said
   An update over a Wren with colors of its own keeps them unless one was picked here. */
const SETS = /*@palettes*/;
const START = 1;      // Neon, what the firmware shows until it's sent a color (START_SET, app/screen.c)
let chosen = null, showing = null, colorNote = '';
/* A set as the FM-1's ROWS screen shows it, small: the header, the held chord's name and its notes, the four
   rows of chords in their kinds' colors with the held one lit, and the knobs' line. */
function setPicture(c) {
  const [, bg, , , , head, ink, dim, maj, min, dom, sus] = c, r = (x, y, w, h, f) => '<rect x="' + x + '" y="' + y + '" width="' + w + '" height="' + h + '" fill="' + f + '"/>';
  let s = r(0, 0, 112, 112, bg) + r(6, 7, 22, 4, ink) + r(37, 4, 22, 10, ink) + r(40, 7, 16, 4, bg) + r(64, 7, 42, 4, dim) + r(6, 19, 20, 11, min) + r(6, 36, 50, 4, dim);
  [[min, maj, maj, min], [min, min, min, min], [sus, min, sus, min], [dom, min, min, maj]].forEach((row, i) => {
    const y = 48 + i * 10;
    s += r(6, y, 4, 4, dim);
    row.forEach((f, k) => { const held = i === 1 && k === 1; s += (held ? r(36, y - 3, 22, 10, f) : '') + r(16 + k * 24, y, 12, 4, held ? bg : f); });
  });
  for (let i = 0; i < 4; i++) s += r(6 + i * 26, 92, 22, 1, head) + r(6 + i * 26, 98, 12, 4, ink);
  return '<svg viewBox="0 0 112 112" shape-rendering="crispEdges" aria-hidden="true">' + s + '</svg>';
}
$('iSets').innerHTML = SETS.map((c, i) => '<label><input type="radio" name="screen" value="' + i + '">' + setPicture(c) +
  '<span class="lbl"><i aria-hidden="true"></i>' + esc(c[0]) + '</span></label>').join('');
$('iSets').onchange = e => pickColor(+e.target.value);
/* The FM-1 answers 67, busy, while it starts up or its flash is in use, so a call is tried again for a while. */
async function screenColor(set) {
  for (let attempt = 0; ; attempt++) {
    try { return (await withLibrary(l => l.query(24, set === undefined ? [] : [set])))[0]; }
    catch (e) {
      if (e.deviceCode === 71 || attempt === 24) throw e;
      if (e.deviceCode === undefined) await release();
      await sleep(500);
    }
  }
}
async function pickColor(set) {
  chosen = set; colorNote = '';
  if (!unit || unit.kind !== 'same' || busy) return render();
  busy = true; render();
  try { showing = await screenColor(set); chosen = null; colorNote = SETS[set][0] + ' is on the FM-1, and it keeps it.'; }
  catch (e) { colorNote = 'The FM-1 didn\'t take the color. Connect it again and pick once more.'; }
  busy = false; portsChanged();
}
/* After an install: the color picked here goes on, and the FM-1 says which it shows. Over stock V15 the page
   shows Neon as picked before anyone picks, so Neon goes on: an FM-1 that ran Wren before can still hold the
   color it had then, since V15 leaves that part of its flash alone. */
async function colorAfterInstall() {
  const set = chosen === null && overStock ? START : chosen;
  try { showing = await screenColor(set === null ? undefined : set); chosen = null; return ''; }
  catch (_) { return set === null ? '' : ' The screen color didn\'t go on: pick one above.'; }
}
function renderColors() {
  const same = !!unit && unit.kind === 'same', on = chosen !== null ? chosen : same ? showing : unit && (unit.kind === 'update' || unit.kind === 'loader' && !overStock) ? null : START;
  $('iSets').querySelectorAll('input').forEach((x, i) => { x.checked = i === on; x.disabled = busy; });
  $('iSetNote').textContent = colorNote || (same ? 'Pick one and the FM-1 changes at once. There\'s nothing to install.' :
    on === null ? 'An update keeps the color you picked last, unless you pick one here.' : 'Goes on with the install. Change it here any time, with no new install.');
}

/* ---------------------------------------------------------------- the way back
   M-VAVE's own Restore original V15: their pinned V15 image, always with force, as their page selects it
   (chooseFirmware sets force for the stock package). On a unit already on V15 their install() only
   writes the 128 factory voices into the four banks. The forced connect right before the write must
   find what the confirmation named, as the install's does. Its question keeps one line, the erase, since
   it's the one thing a restore can't take back (Claude's call, open to review). */
const canRestore = () => !busy && !!stockPkg && !!unit && $('rBacked').checked;
function askRestore() {
  if (!canRestore()) return;
  const voicesOnly = unit.kind === 'stock';
  confirmBox('r', voicesOnly ? 'Ready for the 128 factory voices?' : 'Ready for stock V15?',
    voicesOnly ? [] : ['This erases every kit and project on the FM-1.'].concat(unit.kind === 'loader' ? ['If it ran V16 or other firmware, this page can\'t put that back, and presets, sounds or fonts can come out garbled.'] : unit.kind === 'unknown' ? [(wording(unit) === 'v16' ? 'Going from V16 to V15 hasn\'t been tried here, and presets' : 'Presets') + ', sounds or fonts can come out garbled. This page can\'t put ' + (wording(unit) === 'v16' ? 'V16' : 'that firmware') + ' back.'] : []),
    voicesOnly ? 'Restore the voices' : 'Restore V15', canRestore, runRestore);
}
async function runRestore(about) {
  if (busy) return;
  busy = writing = true; newJob();
  writingNote('restore');
  working('r', 'Checking', 'The page reads the FM-1 again before writing', 0);
  let ok = false;
  const over = about.kind === 'unknown' || about.kind === 'loader';   // what was there before may leave things garbled
  try {
    await release();
    const a = await midiAccess();
    const u = new FM1Web.Updater(a, stockPkg, (text, value) => { if (u.link) port = u.link.input; phase('r', text, value); });
    const r = await linked(signal => u.connect({force: true, signal}));
    if (u.link) u.link.signal = undefined;
    updater = u;
    // Other firmware can answer a forced connect with more than a plain one saw, so it matches by name.
    const now = classify(r);
    if (about.kind === 'unknown' ? now.identity !== about.identity : !sameUnit(now, about)) { port = u.link && u.link.input; await release(); changedTo(now); throw pageError('page:changed'); }
    if (about.kind === 'unknown') finishV15(true);
    await u.install({force: true});
    ok = true;
    unit = {kind: 'stock', identity: STOCK}; fromStock(false); finishV15(false);
  } catch (e) {
    if (String(e && e.message) !== 'page:changed') unit = null;
    failed('r', e);
  } finally { updater = null; writing = false; writingNote(null); }
  if (ok) {
    /* The FM-1 runs stock V15 now, so Wren isn't installed: its tick goes (punch list item 8, 2026-11-09, on
       Frank x FM-1's page). */
    tick('install', false);
    untick();
    good('r', about.kind === 'stock' ? '<b>Restored</b> The 128 factory voices are back. Select a voice on the FM-1 to play.'
      : over ? '<b>Restored</b> Stock V15 is on the FM-1, with its 128 factory voices, and Wren can go on now (step 3). If presets, sounds or fonts look garbled, <a href="https://quixotic7.github.io/MvaveFM1Unbricker/#guide-settings" target="_blank" rel="noopener noreferrer">this guide</a> has fixes to try.'
      : '<b>Restored</b> Stock V15 is back, with its 128 factory voices. The FM-1 runs M-VAVE\'s firmware again.');
  }
  idle('r');
  busy = false; portsChanged();
}

/* ---------------------------------------------------------------- what the page shows
   The header: the status picture next to Connect FM-1, and how to connect in pictures until an FM-1 is
   connected, when the cell is hatched. Its words stay in the page for screen readers (devState, devNote),
   and come into view when they're advice: an error, an FM-1 unplugged, firmware this page can't install
   over, or this page's own firmware failing its check. */
const UNIT = {
  stock: u => ['FM-1 connected: stock V15', 'It runs M-VAVE\'s stock firmware (' + u.identity + ').'],
  same: () => ['FM-1 connected: ' + NAME, 'It already runs the build on this page.'],
  update: u => ['FM-1 connected', 'It runs ' + (herOwn(u) ? '' : 'Frank × FM-1, M-VAVE\'s Open firmware or ') + 'another build of ' + NAME + ' (' + u.identity + ', build ' + String(u.build).slice(0, 16) + ').'],
  loader: () => ['FM-1 in update mode', 'A firmware write didn\'t finish, and the FM-1 is waiting for the rest.'],
  unknown: u => ['FM-1 connected: other firmware', 'It runs ' + u.identity + ', which this page doesn\'t install over. The way back can try stock V15.'],
  v16: () => ['FM-1 connected: stock V16', 'It runs M-VAVE\'s newer stock firmware. Wren goes on over V15 and hasn\'t been tried here with V16. See V15 and V16 in step 3 before you change anything.'],
};
/* Wren has answered with an ID of her own since 1.1. Up to 1.0 she gave the one Open V14 and older builds of Frank give. */
const herOwn = u => !!pkg && u.identity === pkg.product;
/* V16 is treated as any firmware this page doesn't install over, but it's named for what it is. */
const wording = u => u.kind === 'unknown' && u.identity === V16 ? 'v16' : u.kind;
const HOW = 'Plug the FM-1 in by USB, switch it on, press Connect FM-1, and allow MIDI if Chrome asks.';
function device(state, note, look) {
  const st = $('st'), n = $('note'), c = $('connect');
  $('devState').textContent = state;
  $('devNote').textContent = note;
  st.className = 'st' + (look.st ? ' ' + look.st : '');
  st.title = state;
  n.className = 'note ' + look.note + (look.bad ? ' bad' : '');
  $('devNote').className = look.note === 'words' ? '' : 'vh';
  const on = look.button === 'crt';
  c.className = 'btn2 ' + (on ? 'crt' : 'ink');
  c.firstChild.textContent = look.label || (on ? 'Connected' : 'Connect FM-1');
  c.title = on ? 'Connect again' : '';
}
/* Each step's caption: what the FM-1 runs, as that step sees it. An update names this page's release, since
   an older saved copy of the page offers Update over a newer build too, which would take the FM-1 back to
   the page's own (punch list 12, 2026-11-09). RELEASE is what page/build.py read from app/screen.c. */
const RELEASE = $('fwRelease').textContent.trim();
const INSTALL_NOTE = {
  stock: ['Stock V15', 'The first install goes through M-VAVE\'s force flash'],
  update: ['Update', 'Installs ' + NAME + ' ' + RELEASE + ' over the build on the FM-1. If that\'s Frank or M-VAVE\'s Open firmware, restore V15 first (The way back): going straight over hasn\'t been tried'],
  own: ['Update', 'Installs ' + NAME + ' ' + RELEASE + ' over the build of Wren on the FM-1'],
  same: ['Installed', 'This FM-1 already runs this build of Wren. There\'s nothing to install'],
  loader: ['Update mode', 'A firmware write didn\'t finish. If it was Wren\'s install or update, Install Wren finishes it. After anything else, restore V15 first (The way back)'],
  cut: ['Update mode', 'A V15 restore didn\'t finish. Restore original V15 finishes it (The way back), then Wren can go on'],
  unknown: ['Other firmware', 'Coming from someone else\'s custom firmware? Go back to stock V15 first (The way back), then install Wren'],
  v16: ['Stock V16', 'Wren installs over stock V15, and going from V16 to V15 hasn\'t been tried here. See V15 and V16'],
};
const BACKUP_NOTE = {
  stock: ['Stock V15', 'Nothing on a stock FM-1 can be saved from here'],
  update: ['Back up', 'Nothing on the FM-1 changes'],
  same: ['Back up', 'Nothing on the FM-1 changes'],
  loader: ['Update mode', 'Nothing can be read until the write finishes (step 3 if it was Wren\'s install or update, The way back if not)'],
  unknown: ['Other firmware', 'Only Wren, Frank and M-VAVE\'s Open firmware can send the kits and project'],
  v16: ['Stock V16', 'Nothing on a stock FM-1 can be saved from here'],
};
const RESTORE_NOTE = {
  stock: ['Stock V15', 'It already runs V15. Restoring puts its 128 factory voices back'],
  same: ['Wren', 'Restoring puts stock V15 back and erases its kits and projects'],
  update: ['Another build', 'Restoring puts stock V15 back and erases its kits and projects'],
  loader: ['Update mode', 'A firmware write didn\'t finish. Restoring puts stock V15 back and erases the kits and projects'],
  unknown: ['Other firmware', 'Restoring tries M-VAVE\'s force flash, which needs that firmware to speak M-VAVE\'s update protocol'],
  v16: ['Stock V16', 'Going from V16 to V15 hasn\'t been tried here, and this page can\'t put V16 back'],
};
const NOMIDI = 'Installing and backing up need Chrome on a Mac or PC. The steps on this page read fine anywhere.';
/* What a step's picture shows of the FM-1: on, lit, the lanes for this page's own build, the cable running. */
function picture(fig, area) {
  const live = !!unit && unit.kind !== 'unknown', run = !!JOB[area] && writing;
  fig.classList.toggle('on', live || run);
  fig.classList.toggle('lit', live && unit.kind !== 'loader' && !run);
  fig.classList.toggle('gen', live && unit.kind === 'same' && !run);
  fig.classList.toggle('run', run);
}
function render() {
  for (const area of ['i', 'r']) if (asked[area] && asked[area] !== unit) closeConfirms();
  const c = $('connect'), ok = midiOk();
  $('top').classList.toggle('nomidi', !ok);
  c.hidden = !ok;
  if (!ok) device('This browser can\'t install Wren', NOMIDI, {note: 'how'});
  else {
    c.disabled = busy || !basis();
    if (connecting) device('Connecting...', 'Allow MIDI if Chrome asks. Keep the FM-1 plugged in.', {st: 'busy', note: 'how', label: 'Connecting'});
    else if (connectError) device('Couldn\'t connect', connectError.what + ' ' + connectError.next + (connectError.details ? ' ' + connectError.details : ''), {st: 'bad', note: 'words', bad: true});
    else if (unplugged) device('FM-1 unplugged', 'Plug it back in and connect again.', {st: 'bad', note: 'words', bad: true});
    else if (unit) {
      const [s, n] = UNIT[wording(unit)](unit);
      device(s, n, {st: 'on' + (unit.kind === 'loader' ? ' dark' : unit.kind === 'unknown' ? ' alien' : ''), note: unit.kind === 'unknown' ? 'words' : 'hatch', bad: unit.kind === 'unknown', button: 'crt'});
    }
    else if (fwError && stockError) device('FM-1 not connected', 'The page can\'t connect: its firmware failed its check (step 3).', {note: 'words', bad: true});
    else if (fwError && stockPkg) device('FM-1 not connected', 'Wren\'s firmware on this page failed its check (step 3), so it can\'t install Wren. The way back still works.', {note: 'words', bad: true});
    else if (!basis()) device('FM-1 not connected', 'Checking this page\'s firmware first.', {note: 'how'});
    else device('FM-1 not connected', HOW, {note: 'how'});
  }
  const away = !ok ? 'Needs Chrome on a Mac or PC' : 'Connect the FM-1 at the top of the page';
  // The firmware this page carries: its release (page/build.py fills it from app/screen.c's RENDER_RELEASE and
  // RENDER_BETA, the release the FEEL screen's last line shows after its R) is in the page, and its build id
  // comes from the package.
  if (FW && FW.package) {
    $('fwBuild').textContent = String(FW.package.build_id || '').slice(0, 16);
    $('fwBuild').title = String(FW.package.build_id || '');
  }
  const f = fwError ? adviceFor(fwError) : stockError ? adviceFor(stockError) : null;
  $('fwState').textContent = f ? f.what + ' ' + f.next : pkg && stockPkg ? 'Checked in this browser: the firmware, its updater and the stock V15 image pass M-VAVE\'s own checks.' : 'Checking the firmware on this page...';
  $('fwSq').className = 'sq' + (f ? ' r' : pkg && stockPkg ? ' g' : '');
  // Back up.
  const canB = canBackup();
  $('bFig').classList.toggle('on', canB);
  $('backupKits').disabled = $('backupProject').disabled = busy || !canB;
  for (const [id, label] of [['backupKits', 'Back up the kits'], ['backupProject', 'Back up the project']])
    if (!$(id).classList.contains('reading')) $(id).querySelector('span').textContent = label;
  $('bCancel').hidden = !abort;
  const bc = JOB.b || bNote || (unit ? BACKUP_NOTE[wording(unit)] : ['Back up', away]);
  caption('bCap', bc[0], bc[1], bc === bNote);
  // Install.
  renderColors();
  picture($('iFig'), 'i');
  if (!JOB.i) $('install').querySelector('span').textContent = 'Install Wren';
  $('install').disabled = !canInstall() || !$('iConfirm').hidden;
  $('iBacked').disabled = busy;
  // Stock V15 can't be backed up from here (step 2 says so), so its box doesn't ask for a backup (punch list 11).
  $('iBackedText').textContent = unit && /^(stock|v16)$/.test(wording(unit)) ? 'I\'ve saved what I can (step 2)' : 'I\'ve backed up (step 2)';
  $('iGo').hidden = !$('iConfirm').hidden;
  const ic = JOB.i || (!pkg && fwError ? ['Firmware', adviceFor(fwError).what.replace(/\.$/, '')] : unit ? INSTALL_NOTE[unit.kind === 'loader' && v15Cut ? 'cut' : unit.kind === 'update' && herOwn(unit) ? 'own' : wording(unit)] : ['Install', away]);
  caption('iCap', ic[0], ic[1], !JOB.i && !!unit && unit.kind === 'same');
  // The way back.
  picture($('rFig'), 'r');
  if (!JOB.r) $('restore').querySelector('span').textContent = unit && unit.kind === 'stock' ? 'Restore the factory voices' : 'Restore original V15';
  $('restore').disabled = !canRestore() || !$('rConfirm').hidden;
  $('rBacked').disabled = busy;
  $('rGo').hidden = !$('rConfirm').hidden;
  const rc = JOB.r || (unit ? RESTORE_NOTE[wording(unit)] : ['The way back', away]);
  caption('rCap', rc[0], rc[1], false);
}

/* ---------------------------------------------------------------- Play
   Every move on the FM-1 as a step, as on Frank x FM-1's page, whose player this is: open one and it plays on
   the faceplate, a move at a time, with numbered squares as an IKEA sheet has them. A ring points at a button,
   then the button goes down and up once as the ring leaves it, so a press looks like one press. A tap goes down
   four times, a hold goes down and stays, and a turn swings the knob's pointer once, with an arc. A move away
   from the FM-1 ("do") is a card over the faceplate: a drawing and a few words. Only the move in progress shows:
   1.3 s a move on steps of one or two moves, and on longer ones 1.3 s for the press that opens the screen and
   3.75 s for every move after it, with a key still held lit, or let go before the next move where the step is
   slow. As each move lands, the FM-1's own screen, drawn by tools/screens/play.sh, changes to what it shows after
   it, and what changed flashes in a white box. It loops until its step closes or another opens, and runs only
   while Play shows. A picture with labels stood here until 2026-12-29.
   The list is one sitting: every step starts on the screen, and in the state, the one above it leaves, from a new
   install to a recorded take. The three ways to connect and the two to record are each a choice of one.
   A move is [control, what the hand does (left is a turn the other way), the screen after it, the boxes, its caption, a word for the list],
   or away(what's drawn, the words, its caption); a screen is named for
   its PNG in page/img/play, which page/build.py inlines as SHOTS. The list beside the picture is written from
   this, so the two can't differ. */
const LINE = n => [4, 27 + 20 * n, 232, 20], KNOB = n => [4 + 58 * n, 187, 58, 48], NOTICE = [4, 68, 232, 21],
      CHORD = [4, 28, 232, 80], ROW = r => [4, 110 + 19 * r, 232, 22], CELL = (r, c) => [23 + 51 * c, 110 + 19 * r, 52, 22];
const strike = (n, chord) => ['w' + n, 'hold', 'key' + n, [CHORD, CELL(n - 1 >> 2, (n - 1) % 4)], 'KEY ' + n + ' · <b>' + chord + '</b>'];
const family = (name, key, chords) => [strike(1, 'Am7'),
  ...chords.map((c, i) => [key, 'press', name.toLowerCase() + (i + 1), [CHORD], name + ' ' + (i + 1) + ' OF ' + chords.length + ' · <b>' + c + '</b>']),
  [key, 'press', 'key1', [CHORD], name + ' · <b>One more press goes back to the chord as dealt</b>', 'back as dealt']];
const OPENS = (c, screen, img) => [c, 'press', img || screen.toLowerCase(), [], c.toUpperCase() + ' · <b>Opens ' + screen + '</b>', 'opens ' + screen];
const away = (pic, t, cap) => [null, 'do', null, [], cap, pic, t];
const take = n => ['w' + n, 'hold', 'take' + n, [CHORD, CELL(0, n - 1)], 'KEY ' + n + ' · <b>Hold it for as long as you want the chord</b>'];
const ARP_ON = 'Have the arp on and its screen up, as Turn the arp on leaves it.', HEAR = 'Play a key after a turn to hear it. A chord you\'re already holding stays as it was.', EITHER = 'Either set of these black keys works.';
const PLAY = [
  {group: 'Start here', steps: [
    {name: 'Connect an OP-1 Field', start: 'rows', note: 'Use Bluetooth. Over USB the Field lists the FM-1 but shows it as disconnected, and no notes arrive. If the notes arrive and nothing sounds, the Field is on another MIDI channel: set it to 1, under COM, then T1, on the MIDI page.',
      cap: 'Connect · <b>Wren makes no sound. The Field plays the chords</b>', moves: [
      away('op-bt', ['On the Field, open COM']), away('op-bt', ['Pair FM1 Community B, the', 'Bluetooth one']), away('op-syn', ['Choose a synth']), strike(1, 'The Field plays the chord')]},
    {name: 'Connect a computer', start: 'rows', note: 'The FM-1 is an audio device too. If the computer\'s sound goes quiet, set its sound output back to your speakers. If the app can\'t open FM1 Community, this page may be holding it: reload the page and leave <b>Connect FM-1</b> alone.',
      cap: 'Connect · <b>Wren makes no sound. A synth in your music app plays the chords</b>', moves: [
      away('usb', ['Connect the FM-1 to the', 'computer by USB']), away('pc-syn', ['In your music app, put a', 'synth on a track']), away('pc-in', ['Pick FM1 Community as', 'its MIDI input']), strike(1, 'The synth plays the chord')]},
    {name: 'Connect an iPad', start: 'rows', note: 'In GarageBand the list is under Settings, Advanced, Bluetooth MIDI Devices. The iPad\'s own Bluetooth settings show only <b>FM1 Community</b>, the FM-1\'s audio side. Leave that one disconnected, or the iPad sends its sound there.',
      cap: 'Connect · <b>Wren makes no sound. A synth in your music app plays the chords</b>', moves: [
      away('pad-bt', ['In the iPad\'s music app,', 'open its Bluetooth MIDI list']), away('pad-bt', ['Pair FM1 Community_BLE']), away('pad-syn', ['Choose a synth in the app']), strike(1, 'The synth plays the chord')]}]},
  {group: 'The white keys', steps: [
    {name: 'Play a chord', start: 'played', up: 'played4', slow: true, cap: 'ROWS · <b>Each white key is a chord, for as long as you hold it</b>',
      moves: [strike(1, 'Am7'), strike(2, 'Dm7'), strike(3, 'G7'), strike(4, 'Fmaj7')]},
    {name: 'Move to another row', start: 'played4', up: 'played13', slow: true, cap: 'ROWS · <b>Every four white keys are a row, a progression of its own</b>',
      moves: [strike(1, 'Row 1 starts here'), strike(5, 'Row 2 starts here'), strike(9, 'Row 3 starts here'), strike(13, 'Row 4 starts here')]}]},
  {group: 'The black keys', steps: [
    {name: 'Suspend a chord', start: 'played13', also: ['b6'], note: EITHER, cap: 'SUS · <b>Steps the chord you hold through its sus versions</b>', moves: family('SUS', 'b1', ['Asus2', 'Asus4', 'A7sus4', 'A9sus4'])},
    {name: 'Color a chord', start: 'played', also: ['b7'], note: EITHER, cap: 'COLOR · <b>Adds notes to the chord you hold, or takes them away</b>', moves: family('COLOR', 'b2', ['Am', 'Am6', 'Amadd9', 'Am9'])},
    {name: 'Flip a chord', start: 'played', also: ['b8'], note: EITHER, cap: 'FLIP · <b>Turns a minor chord major, or a major chord minor</b>', moves: family('FLIP', 'b3', ['A', 'A6', 'A7', 'A9'])},
    {name: 'Change its voicing', start: 'played', also: ['b9', 'b10'], note: EITHER, cap: 'VOICE − and + · <b>Move the chord you hold down or up an inversion</b>',
      moves: [strike(1, 'Am7'), ['b5', 'press', 'voice1', [NOTICE], 'VOICE + · <b>Up an inversion</b>'], ['b5', 'press', 'voice2', [NOTICE], 'VOICE + · <b>Up another</b>'],
        ['b4', 'press', 'voice1', [NOTICE], 'VOICE − · <b>Back down one</b>'], ['b4', 'press', 'voice4', [NOTICE], 'VOICE − · <b>And back as dealt</b>', 'back as dealt']]},
    {name: 'Change it by knob', start: 'played', cap: 'SELECT · <b>Voices the last key you played, held or not</b>', moves: [strike(1, 'Am7'), ['select', 'turn', 'voice1', [NOTICE], 'SELECT · <b>Up an inversion, on any key you played last, held or not</b>'],
      ['select', 'left', 'voice4', [NOTICE], 'SELECT · <b>And back as dealt</b>', 'back as dealt']]}]},
  {group: 'ROWS', open: 'HOME', steps: [
    {name: 'Deal new chords', start: 'played', note: HEAR, cap: 'ROWS · <b>Knobs 1 to 4 each deal their row another progression</b>',
      moves: [OPENS('home', 'ROWS', 'played'), ...[1, 2, 3, 4].map(n => ['k' + n, 'turn', 'row' + n, [NOTICE, ROW(n - 1), KNOB(n - 1)]])]},
    {name: 'Set the key', start: 'dealt', note: HEAR, cap: 'ROWS · <b>PRESETS sets the key, on every screen</b>', moves: [OPENS('home', 'ROWS', 'dealt'), ['presets', 'turn', 'key-up', [[4, 2, 66, 22], NOTICE]]]},
    {name: 'Set the scale', start: 'keyed', note: HEAR, cap: 'ROWS · <b>ALGORITHM sets the scale, on every screen but ARP</b>', moves: [OPENS('home', 'ROWS', 'keyed'), ['algorithm', 'turn', 'scale-up', [[4, 2, 66, 22], NOTICE]]]},
    {name: 'Move an octave', start: 'scaled', note: 'Play a key after a press to hear it. A chord you\'re already holding stays as it was.', cap: 'ROWS · <b>OCT − and OCT + move every chord, on every screen</b>', moves: [OPENS('home', 'ROWS', 'scaled'), ['octp', 'press', 'oct-up', [NOTICE], 'OCT + · <b>Moves every chord up, on every screen</b>'], ['octm', 'press', 'oct-down', [NOTICE], 'OCT − · <b>And back down</b>']]}]},
  {group: 'CHORD', open: 'EDIT', steps: [
    {name: 'Choose the kind of chords', start: 'scaled', note: HEAR, cap: 'CHORD · <b>Knobs 1 to 4: Genre, Size, Deviation and Bass</b>', moves: [OPENS('edit', 'CHORD'),
      ['k1', 'turn', 'chord-genre', [LINE(0), LINE(1), LINE(3)], 'GENRE · <b>Sets Size and Bass to its own, until you turn them</b>'],
      ['k2', 'left', 'chord-size', [LINE(1), KNOB(1)], 'SIZE · <b>Triads, 7ths or 9ths</b>'],
      ['k3', 'turn', 'chord-dev', [LINE(2), KNOB(2)], 'DEVIATION · <b>How far the chords stray from the genre</b>'],
      ['k4', 'left', 'chord-bass', [LINE(3), KNOB(3)], 'BASS · <b>No bass note, the root, or any note of the chord</b>']]}]},
  {group: 'FEEL', open: 'FX', steps: [
    {name: 'Loosen the chords up', start: 'chord-set', note: HEAR + ' With the arp on, Strum and Humanize\'s delay rest.', cap: 'FEEL · <b>Knobs 1 to 4: Humanize, Strum, Direction and Voice-lead</b>', moves: [OPENS('fx', 'FEEL'),
      ['k1', 'turn', 'feel-hum', [LINE(0), KNOB(0)], 'HUMANIZE · <b>Loosens the timing and the velocity</b>'],
      ['k2', 'turn', 'feel-strum', [LINE(1), KNOB(1)], 'STRUM · <b>How long the notes take to roll out</b>'],
      ['k3', 'turn', 'feel-dir', [LINE(2), KNOB(2)], 'DIRECTION · <b>The order they roll in</b>'],
      ['k4', 'turn', 'feel-vl', [LINE(3), KNOB(3)], 'VOICE-LEAD · <b>Keeps each chord close to the one before it</b>']]}]},
  {group: 'ARP', open: 'ARP', steps: [
    {name: 'Turn the arp on', start: 'feel-set', note: 'If the ARP screen is already up, one press is enough. The arp plays one key at a time: a new key takes over on its next step, even while you still hold the old one.', cap: 'ARP · <b>Opens its screen, then turns the arp on and off</b>', moves: [OPENS('arp', 'ARP'), ['arp', 'press', 'arp-on', [LINE(0)], 'ARP · <b>Pressed again there, turns the arp on</b>', 'turns it on'],
      ['w1', 'hold', 'arp-key', [], 'KEY 1 · <b>A held chord now plays one note at a time</b>']]},
    {name: 'Shape the arp', start: 'arp-key', note: ARP_ON + ' Hold a key while you turn, to hear it.', cap: 'ARP · <b>Knobs 1 to 4: Pattern, Rate, Octaves and Gate</b>', moves: [
      ['k1', 'turn', 'arp-pattern', [LINE(1), KNOB(0)], 'PATTERN · <b>25 orders to play the notes in</b>'],
      ['k2', 'turn', 'arp-rate', [LINE(2), KNOB(1)], 'RATE · <b>From 1/4 to 1/32T</b>'],
      ['k3', 'turn', 'arp-octaves', [LINE(3), KNOB(2)], 'OCTAVES · <b>One to four</b>'],
      ['k4', 'turn', 'arp-gate', [LINE(4), KNOB(3)], 'GATE · <b>How long each note lasts</b>']]},
    {name: 'Set the tempo', start: 'arp-shaped', note: ARP_ON + ' Hold a key while you turn, to hear it.', cap: 'ARP · <b>ALGORITHM sets the arp\'s tempo on this screen</b>', moves: [['algorithm', 'turn', 'arp-tempo', [LINE(5)]]]},
    {name: 'Tap the tempo', start: 'arp-timed', note: 'Two taps or more, in time. With the arp on, hold a key to hear it.', cap: 'SEQ · <b>Taps the arp\'s tempo, on every screen</b>', moves: [['seq', 'tap', 'arp-tap', [LINE(5)]]]},
    {name: 'Keep the arp going', start: 'arp-tapped', note: ARP_ON, cap: 'HOLD · <b>The last black key keeps the arp going without your hand</b>', moves: [
      ['b11', 'press', 'hold-on', [LINE(6)], 'HOLD · <b>On, with the arp on</b>', 'on'], ['w1', 'press', 'hold-key', [], 'KEY 1 · <b>The arp plays on after you let go</b>'],
      ['b11', 'press', 'hold-off', [LINE(6)], 'HOLD · <b>Off, and the arp stops</b>', 'off']]},
    {name: 'Turn the arp off', start: 'arp-tapped', note: ARP_ON + ' From another screen, the first press only opens this one.', cap: 'ARP · <b>With the arp on, turns it off, and a held key is a whole chord again</b>', moves: [['arp', 'press', 'arp-off', [LINE(0)], null, 'turns it off']]},
    {name: 'Every pattern', list: ['Up, Down, Up Down, Down Up, Up Down Repeat, Down Up Repeat, Random', '<b>Thumb</b> Up, Down, Up Down, Down Up', '<b>Pinky</b> Up, Down, Up Down, Down Up',
      '<b>Skip</b> Up, Down, Up Down, Down Up', 'Converge, Diverge, Converge Diverge, Diverge Converge', 'As Played, As Played Reverse, in the order FEEL\'s Direction sets']}]},
  {group: 'Record', steps: [
    {name: 'Record on a computer or iPad', start: 'arp-stopped', up: 'taken', slow: true, note: 'Connect a computer or Connect an iPad, at the top, comes first. The moves are the same on both. Nobody has recorded Wren this way yet.', cap: 'Record · <b>With the arp off, the app records each chord\'s notes for as long as you hold its key</b>', moves: [
      OPENS('home', 'ROWS', 'unplayed'), away('pc-rec', ['Start recording on the', 'synth\'s track in the app']), take(1), take(2), take(3), take(4), away('pc-stop', ['Stop the app. The take is', 'notes you can edit'])]},
    {name: 'Record on an OP-1 Field', start: 'arp-stopped', up: 'taken', slow: true, note: 'Connect an OP-1 Field, at the top, comes first. If the Field counts in, play after it. Nobody has recorded Wren this way yet.', cap: 'Record · <b>With the arp off, the Field records the synth on its tape as you play</b>', moves: [
      OPENS('home', 'ROWS', 'unplayed'), away('op-tape', ['On the Field, press tape', 'and go back to its start']), away('op-tape', ['Pick an empty track,', 'T1 to T4']), away('op-rec', ['Hold rec and press play']), take(1), take(2), take(3), take(4), away('op-stop', ['Press stop on the Field'])]},
    {name: 'Play the take without Wren', start: 'taken', up: 'over-done', slow: true, note: 'It should work the same on a computer, an iPad and the Field. Nobody has tried it yet.', cap: 'Record · <b>With no key held and the arp off, Wren is silent. What you hear is the take</b>', moves: [
      away('any-play', ['Go back to the start of the', 'take and play it, with your', 'hands off the FM-1']), ['w9', 'hold', 'over1', [CHORD, CELL(2, 0)], 'KEY 9 · <b>Play over the take, and you hear both</b>'], away('any-stop', ['Stop the app or the tape'])]},
    {name: 'Record the arp in an app', start: 'over-done', slow: true, note: 'The arp keeps its own tempo and can\'t follow the app\'s, so set the app to match. Nobody has recorded it this way yet.', cap: 'Record · <b>With the arp off to begin with, turn it on, record it on a computer or iPad, and turn it off</b>', moves: [
      OPENS('arp', 'ARP', 'arp-stopped'), ['arp', 'press', 'arp-on-again', [LINE(0)], 'ARP · <b>Pressed again there, turns the arp on</b>', 'turns it on'], away('pc-bpm', ['Set the app to the TEMPO', 'on the ARP screen']), away('pc-rec', ['Start recording on the', 'synth\'s track in the app']),
      ['w1', 'hold', 'arp-tapped', [], 'KEY 1 · <b>Press it on the app\'s first beat, since the arp starts with the key</b>'], away('pc-stop', ['Let go, and stop the app']), ['arp', 'press', 'arp-off', [LINE(0)], 'ARP · <b>Turns the arp off, so the take can play without Wren</b>', 'turns it off']]}]},
  {group: 'Every screen', steps: [
    {name: 'Save', start: 'arp-stopped', cap: 'SAVE · <b>Nothing is kept until you press it</b>', moves: [['save', 'press', 'saved', [[4, 2, 232, 22]]]]},
    {name: 'What puts a chord back', list: ['A key keeps the version and voicing you leave it on.', '<b>Dealing its row again</b> clears both.',
      '<b>Genre, Size, Deviation or Bass</b> puts every key\'s version back as dealt and keeps the voicings.']},
    {name: 'If you hear nothing', list: ['Wren only sends MIDI, so the sound and the volume are your synth\'s. MASTER does nothing here.', 'Wren sends on MIDI channel 1 only. An OP-1 Field on any other channel shows the notes arriving but stays silent. Set it to 1 under COM, then T1, on the MIDI page.', 'The FM-1 keeps one Bluetooth MIDI connection at a time. If your synth can\'t find it, disconnect the other device first.', '<b>OUT</b> on the FEEL screen lights USB or BT when that connection is up.']},
    {name: 'If you hear every note twice', list: ['Wren plays through USB and Bluetooth at once. If the same computer or iPad has both, disconnect one.']},
    {name: 'What does nothing', list: ['SEL, ENV, LFO, GLO, PLAY, REC and MASTER have no job in Wren.']}]}];
const VERB = {press: 'Press', hold: 'Hold', turn: 'Turn', left: 'Turn left', tap: 'Tap 4 times'};
const NAMES = {b1: 'SUS', b2: 'COLOR', b3: 'FLIP', b4: 'VOICE −', b5: 'VOICE +', b11: 'HOLD', octm: 'OCT −', octp: 'OCT +'};
const nameOf = c => NAMES[c] || (c[0] === 'w' ? 'KEY ' + c.slice(1) : /^k\d$/.test(c) ? 'KNOB ' + c[1] : c.toUpperCase());
/* Frank's player takes its steps in this shape. */
const STEPS = PLAY.flatMap(g => g.steps).filter(s => s.moves).map(s => ({start: s.start, cap: s.cap, up: s.up, slow: !!s.slow, also: s.also || [],
  f: s.moves.map(([c, k, img, box, cap, x, t]) => k === 'do' ? {c, k, pic: x, t, cap} : {c, k, img, box, cap})}));
/* Where each control sits, read off the faceplate itself. */
const GEO = {};
document.querySelectorAll('#fp .c').forEach(g => {
  const o = g.querySelector('circle'), r = g.querySelector('rect'), at = (e, k) => +e.getAttribute(k);
  GEO[g.dataset.c] = o ? ['knob', at(o, 'cx'), at(o, 'cy')] : ['key', at(r, 'x'), at(r, 'y'), at(r, 'width'), at(r, 'height')];
});
{
  let n = 0;
  const roll = (s, body) => '<details class="roll" name="play"' + (s.moves ? ' data-step="' + n++ + '"' : ' data-list') + '><summary>' + s.name + '</summary>' + (s.note ? '<p class="mv">' + s.note + '</p>' : '') + body + '</details>';
  $('moves').innerHTML = PLAY.map(g => '<div class="grp lbl">' + (g.open && g.open !== g.group ? '<span data-screen="tab">' + g.group + '</span> · ' + g.open : g.group) + '</div>' + g.steps.map(s => roll(s, s.moves ?
    '<ol class="do">' + s.moves.map(([c, k, , , , x, t], i) => '<li><b>' + (i + 1) + '</b>' + (k === 'do' ? '<span class="say">' + t.join(' ') + '</span>' : '<span>' + VERB[k] + '</span><em>' + nameOf(c) + (x ? ' <i>' + x + '</i>' : '') + '</em>') + '</li>').join('') + '</ol>' :
    '<ul class="rows">' + s.list.map(t => '<li>' + t + '</li>').join('') + '</ul>')).join('')).join('');
}
/* The drawing follows the one fold-out that's open: its move plays, and with none open, or one that's a list,
   the drawing rests. Until 2026-12-29 only opening a move told it anything, so the last move played on beside a
   list. Every toggle ends in follow(), which reads the page as it stands, so it doesn't matter which of two
   fold-outs reports first. playing is the move on the drawing, or null at rest. */
let playOn = false, playWired = false, playTimers = [], playing = null;
function playClear() { playTimers.forEach(clearTimeout); playTimers = []; playing = null; }
function playStop() { playOn = false; playClear(); }
function follow() {
  if (!playOn) return;
  const dd = document.querySelector('#moves details[open]'), n = dd && dd.dataset.step ? +dd.dataset.step : null;
  if (n === null) rest(); else if (n !== playing) play(n);
}
function playStart() {
  if (playOn) return;
  playOn = true;
  if (!playWired) {
    playWired = true;
    const rolls = [...document.querySelectorAll('#moves details')];
    rolls.forEach(dd => dd.addEventListener('toggle', () => {
      if (dd.open) rolls.forEach(o => { if (o !== dd) o.open = false; });     /* a browser that doesn't know details' name */
      follow();
      if (dd.open && playOn) inSight(dd);
    }));
    document.querySelector('#moves [data-step]').open = true;
  }
  follow();
}
/* Opening a move closes the one before it, so what was pressed can slide up behind the drawing on a phone, or off
   the top of the window: its heading comes back to just under whichever it is. And if the drawing runs off the foot
   of the window, or the footer has pushed it off the top, the page scrolls to show the whole of it, as far as the heading allows. */
function inSight(dd) {
  let fig = $('fpFig').getBoundingClientRect(), at = dd.getBoundingClientRect(), over = fig.left < at.right && fig.right > at.left;
  const edge = over ? Math.max(0, fig.bottom) : 0;
  if (at.top < edge) window.scrollBy(0, at.top - edge);
  fig = $('fpFig').getBoundingClientRect(); at = dd.getBoundingClientRect();
  const low = Math.min(fig.bottom - innerHeight, fig.top, at.top - (over ? fig.bottom : 0));
  if (low > 0) window.scrollBy(0, low);
  else if (!over && fig.top < 0) window.scrollBy(0, Math.max(fig.top, dd.firstElementChild.getBoundingClientRect().bottom - innerHeight));
}
function rest() {
  playClear();
  $('ov').replaceChildren(); $('boxes').replaceChildren();
  $('fpFig').querySelectorAll('.c').forEach(g => g.classList.remove('on', 'open', 'down', 'fxk'));
  $('fp').classList.remove('away');
  $('scr').setAttribute('href', SHOTS.rows);
  $('fpCap').innerHTML = 'ROWS · <b>Wren on the FM-1\'s screen</b>';
}
const NS = 'http://www.w3.org/2000/svg';
function play(n) {
  const fig = $('fpFig'), ov = $('ov'), img = $('scr'), boxes = $('boxes'), cap = $('fpCap');
  const by = {}; fig.querySelectorAll('.c').forEach(g => { by[g.dataset.c] = g; });
  const shot = name => SHOTS[name] || '';
  const el = (name, attrs, parent) => { const e = document.createElementNS(NS, name); for (const k in attrs) e.setAttribute(k, attrs[k]); (parent || ov).appendChild(e); return e; };
  function setBoxes(list, blink) {
    while (boxes.firstChild) boxes.removeChild(boxes.firstChild);
    (list || []).forEach(b => { el('rect', {'class': 'box' + (blink ? ' blink' : ''), x: 300 + b[0], y: 52 + b[1], width: b[2], height: b[3], rx: 2}, boxes); });
  }
  /* A card for a move away from the FM-1: the Field, a computer or an iPad with what to do on it, and the words. */
  function card(f, i) {
    const grp = el('g', {'class': 'gs do'}), g = el('g', {'class': 'pic'}, grp), top = 312 - 22 * f.t.length - 70, [on, pic] = f.pic === 'usb' ? ['pc', 'usb'] : f.pic.split('-');
    const d = p => el('path', {d: p}, g), solid = p => el('path', {'class': 'solid', d: p}, g);
    el('rect', {'class': 'card', x: 140, y: 122, width: 720, height: 380, rx: 6}, g);
    const y = top + (on === 'op' ? 28 : 42);
    if (on === 'op') {     /* a small keyboard: a screen over its keys */
      d('M380 ' + (top - 4) + 'h240v102h-240zM460 ' + (top + 4) + 'h80v48h-80zM380 ' + (top + 62) + 'h240' + [1, 2, 3, 4, 5, 6, 7, 8, 9].map(n => 'M' + (380 + 24 * n) + ' ' + (top + 62) + 'v36').join(''));
    } else if (on === 'pad') d('M430 ' + (top - 8) + 'h140q8 0 8 8v84q0 8 -8 8h-140q-8 0 -8 -8v-84q0 -8 8 -8z');
    else {
      d('M430 ' + top + 'h140v84h-140zM410 ' + (top + 98) + 'h180l-14 -14h-152z');
      if (pic === 'usb') d('M410 ' + (top + 91) + 'h-60q-24 0 -24 -24v-20M306 ' + (top + 3) + 'h40v44h-40zM318 ' + (top + 14) + 'h16M318 ' + (top + 26) + 'h16');
    }
    if (pic === 'rec') solid('M500 ' + (y - 16) + 'a16 16 0 1 0 .1 0z');
    if (pic === 'stop') solid('M486 ' + (y - 14) + 'h28v28h-28z');
    if (pic === 'play') solid('M488 ' + (y - 18) + 'l30 18l-30 18z');
    if (pic === 'in') d('M500 ' + (y - 26) + 'v36M486 ' + (y - 4) + 'l14 14l14 -14M474 ' + (y + 24) + 'h52');
    if (pic === 'bpm') d('M484 ' + (y + 24) + 'l10 -48h12l10 48zM500 ' + (y + 10) + 'l16 -30');
    if (pic === 'bt') d('M490 ' + (y - 9) + 'l20 18l-10 9v-36l10 9l-20 18');
    if (pic === 'syn') d('M468 ' + y + 'q8 -30 16 0t16 0t16 0t16 0');
    if (pic === 'tape') d('M482 ' + (y - 9) + 'a9 9 0 1 0 .1 0zM518 ' + (y - 9) + 'a9 9 0 1 0 .1 0zM482 ' + (y + 9) + 'h36');
    f.t.forEach((line, j) => { el('text', {'class': 'say', x: 500, y: top + 160 + j * 44, 'text-anchor': 'middle'}, g).textContent = line; });
    el('rect', {'class': 'n', x: 128, y: 110, width: 36, height: 36}, grp);
    el('text', {'class': 'big', x: 146, y: 135, 'text-anchor': 'middle'}, grp).textContent = String(i + 1);
    return grp;
  }
  function mark(f, i) {
    if (f.k === 'do') return card(f, i);
    const g = GEO[f.c], grp = el('g', {'class': 'gs ' + f.k}), m = f.k === 'left' ? -1 : 1;
    let x, y;
    if (g[0] === 'knob') {
      x = g[1] - 60; y = g[2] - 12;
      el('path', {'class': 'arc', d: 'M' + (g[1] - 19 * m) + ' ' + (g[2] + 23) + 'A30 30 0 1 ' + (m > 0 ? 1 : 0) + ' ' + (g[1] + 19 * m) + ' ' + (g[2] + 23)}, grp);
      el('path', {'class': 'arc', d: 'M' + (g[1] + 13 * m) + ' ' + (g[2] + 20) + 'L' + (g[1] + 19 * m) + ' ' + (g[2] + 23) + 'L' + (g[1] + 21 * m) + ' ' + (g[2] + 16)}, grp);
    } else {
      x = g[1] - 8; y = g[2] - 14;
      el('rect', {'class': 'ring', x: g[1] - 4, y: g[2] - 4, width: g[3] + 8, height: g[4] + 8, rx: 9}, grp);
    }
    el('rect', {'class': 'n', x, y, width: 24, height: 24}, grp);
    el('text', {x: x + 12, y: y + 17, 'text-anchor': 'middle'}, grp).textContent = String(i + 1);
    return grp;
  }
  const s = STEPS[n];
  playClear();
  playing = n;
  while (ov.firstChild) ov.removeChild(ov.firstChild);
  setBoxes(null);
  Object.keys(by).forEach(id => {
    const used = s.f.some(f => f.c === id);
    by[id].classList.toggle('on', used); by[id].classList.remove('open', 'down');
    by[id].classList.toggle('fxk', s.also.includes(id));
  });
  const marks = s.f.map(mark), key = f => by[f.c] && by[f.c].classList;
    /* One press: down as the ring leaves it, then up, unless it's held. */
  function press(f, i, at, last) {
    playTimers.push(setTimeout(() => { marks[i].classList.add('hit'); key(f).add('open', 'down'); }, at));
    if (f.k === 'hold') return;
    playTimers.push(setTimeout(() => {
      key(f).remove('down'); key(f).remove('open');
      marks[i].classList.remove('hit'); if (last) marks[i].classList.add('sent');
    }, at + (f.k === 'press' ? 400 : 200)));
  }
  function land(f) {
    if (f.img) img.setAttribute('href', shot(f.img));
    setBoxes(f.box);
    cap.innerHTML = f.cap || s.cap;
  }
  /* the last key let go: the screen as it is with no key down */
  function letGo() { img.setAttribute('href', shot(s.up)); setBoxes(null); }
  /* the move before goes quiet when the next starts, unless its key is still held down */
  function quiet(j) {
    const p = s.f[j], held = p.k === 'hold' && !s.slow;
    marks[j].classList.remove('go');
    if (held) marks[j].classList.add('done'); else marks[j].classList.remove('done');
    if (!held && p.c) key(p).remove('open', 'down');
    if (p.k === 'hold' && s.up && s.f[j + 1].k === 'do') letGo();
  }
  const at = [], quick = [];
  let t = 0;
  s.f.forEach((f, i) => {
    quick.push(s.f.length <= 2 || i === 0 && ['home', 'edit', 'fx', 'arp'].includes(f.c));
    at.push(t); t += f.k === 'tap' ? 2600 : quick[i] ? 1300 : 3750;
  });
  const END = t, LOOP = END + 2400, landAt = i => at[i] + (s.f[i].k === 'tap' ? 2000 : quick[i] || s.slow ? 800 : 1400);
  (function cycle() {
    img.setAttribute('href', shot(s.start)); setBoxes(null); cap.innerHTML = s.cap;
    marks.forEach((m, i) => { m.classList.remove('go', 'done', 'hit', 'sent'); if (s.f[i].c) key(s.f[i]).remove('open', 'down'); });
    s.f.forEach((f, i) => {
      playTimers.push(setTimeout(() => {
        if (i) quiet(i - 1);
        marks[i].classList.add('go'); $('fp').classList.toggle('away', f.k === 'do'); if (f.k === 'do') cap.innerHTML = f.cap || s.cap;
        if (/turn|left/.test(f.k)) { key(f).toggle('left', f.k === 'left'); key(f).add('open'); }
      }, at[i]));
      const hits = {press: [150], hold: [150], tap: [1550, 1050, 550, 50]}[f.k] || [];
      hits.forEach((before, j) => press(f, i, landAt(i) - before, j === hits.length - 1));
      playTimers.push(setTimeout(() => land(f), landAt(i)));
    });
    playTimers.push(setTimeout(() => {
      const j = s.f.length - 1, l = s.f[j];
      marks[j].classList.remove('go'); marks[j].classList.add('done');
      if (l.c && (s.slow || l.k !== 'hold')) key(l).remove('open', 'down');
      $('fp').classList.remove('away'); if (s.up && l.k === 'hold') letGo();
      if (s.slow) marks[j].classList.remove('done');
    }, END));
    playTimers.push(setTimeout(cycle, LOOP));
  })();
}

/* ---------------------------------------------------------------- wiring */
$('connect').onclick = connect;
$('backupKits').onclick = backupKits;
$('backupProject').onclick = backupProject;
$('bCancel').onclick = () => { if (abort) abort.abort(); };
$('install').onclick = askInstall;
$('restore').onclick = askRestore;
$('iBacked').onchange = $('rBacked').onchange = render;
/* Leaving mid-write can leave the FM-1 in update mode. */
window.addEventListener('beforeunload', e => { if (writing || busy) { e.preventDefault(); e.returnValue = ''; } });
/* A visitor who has ticked the steps so far lands on the first unticked one, then on Install, the last. */
const firstOpen = TICKED.find(k => !done[k]);
go(PANELS[location.hash.slice(1)] ? location.hash.slice(1) : firstOpen || 'play');
render();
loadFirmware();
