#!/usr/bin/env python3
"""
Wren x FM-1's install page (built as Wren × FM-1.html), in headless Chrome, against a fake FM-1 at
the SysEx level. The page and this test are Frank x FM-1's, trimmed to Back up, Install and The way
back, which is why both keep Frank's file names.

    python3 -I page/test/generate.py FIXTURE PAGES [SCENARIO...]

FIXTURE is the folder page/test/fixture.py wrote, and PAGES the folder page/build.py built the page into
from its firmware (page/build.py --firmware FIXTURE/firmware/FM1-Official-Open-Source.html --out PAGES),
never build/page, where only a page with the laptop's real firmware belongs. SCENARIO names scenario
functions (newUser, tagged, ...) to run only those.
The page runs unchanged: M-VAVE's code in it talks to page/test/fakefm1.js, which stands behind
navigator.requestMIDIAccess and plays one FM-1 per scenario:

  new user    stock V15: connect (the status picture plugs in, the how-to cell is hatched, Connect FM-1
              says Connected), nothing to back up, install over stock (force, no arming; the caption
              names the force flash before the question, Over stock V15 its risks), the FM-1 comes back
              as Wren with the fixture's flash image byte for byte, and the page says so in one line;
              then the way back, which says it erases the kits and projects: V15's flash image byte for
              byte, armed with its hash, the 128 factory voices
  update      another build (Frank, as the fake plays it) with two kits and a project: both backups
              byte for byte, a normal update (capability, then arming with the fixture's build id)
  same        this build already: nothing to install
  resume      USB pulled mid-write, plugged back in update mode, Install finishes it
  tagged      the updater answering ota-FM1C_ and the build, as on the unit on 2026-10-27: an update
              finishes, and so does a write resumed from update mode, both without force (updaterFor)
  errors      a refused package, no answer, no ports, the wrong build after a write, a busy updater,
              refused voices, unknown firmware, Chrome 152 on a Mac, no reconnect, MIDI denied, a
              corrupted kit read, and an index read wrong three ways no kit's own CRC catches (a name
              byte, a place, kit 1's CRC); each must show what happened and what to do next
  confirms    a question answers for the unit it was asked about: a new connect closes it, and Yes writes
              nothing to an FM-1 that changed or with the backup box unticked
  next        four tabs, Welcome, Back up, Install and Play, then the rail's hatched cell; Next opens the step after
              it, from its top, and ticks nothing; it lights once the step's tick is checked, the count
              after the tabs follows the ticks, Play and The way back hatch it, and The way back at the
              foot opens its step from its top; the ticks are this build's alone, Frank x FM-1's
              included, and a visitor lands on the first unticked step, then on Play
  another     another page's library beside it on the same FM-1 floods this page's idle link with replies;
  page        the next backup empties it and reads on the link it kept, and a transfer that meets M-VAVE's
              error anyway connects again, once, and finishes
  phone       375 px wide with no Web MIDI: no sideways scroll on any step, the tabs fit, and the header says
              to use a computer in place of the how-to, the status picture and Connect FM-1

The page's own words are checked too: its title and header name Wren × FM-1, never "for FM-1", nothing
it says tells anyone to install Frank or names a step past 3, and the footer credits Worn PK with no
"Single file" line or dataset credit.

It also holds the page's error table to M-VAVE's code: every message sdk/WebUpdate.js and
sdk/Samples.js can raise on this page's paths needs an entry (OUT_OF_SCOPE lists the ones it can't
reach, each of which must still exist in the source). Prints one summary; exits 1 on any problem.
"""
import http.server
import json
import os
import re
import shutil
import socketserver
import subprocess
import sys
import tempfile
import threading

HERE = os.path.dirname(os.path.realpath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
CHROME = os.environ.get("CHROME") or "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
PAGE = "Wren × FM-1.html"

# Messages in M-VAVE's code that this page never reaches, by where they come from: the DX7 voice and
# bank tools, project and sound file import, project saving, M-VAVE's own sample read and write, their
# factory-sample step, WAV import and the sampler page. Each must still be in the source.
OUT_OF_SCOPE = {
    "DX7 音色长度无效", "DX7 参数越界：", "请选择 DX7 单音色或 32 音色 .syx 文件", "DX7 SysEx 消息无效", "DX7 数据类型或长度不匹配",
    "DX7 音色校验失败", "DX7 音色库长度或通道无效", "请选择包含 32 个音色的 DX7 音色库", "MIDI 通道无效",
    "项目备份文件长度无效", "项目备份校验失败", "音色长度无效", "音色文件长度无效", "音色格式无效", "音色校验失败",
    "请先将延迟切换为旧版支持的 FREE 时间（约 353 毫秒以内），再写入旧固件", "请先更新设备固件，再写入含调音设置的项目",
    "请先更新设备固件，再写入含 ARP 设置的项目", "请选择设备项目槽", "设备工作区与待保存项目不一致，尚未写入项目槽",
    "保存后的读回校验不一致，请重新连接并检查设备项目槽", "设备采样库尚未就绪，可用内置库恢复", "采样读回已取消，尚未确认写入结果",
    "采样片段不完整", "设备采样库忙，请稍后重试", "已取消", "已取消；请重新写入完整采样库恢复", "设备采样读回不一致，写入未确认成功；请重试",
    "请先更新固件以使用 128 音色库", "音色库组号无效", "音色库读回不一致，请重新读取检查", "音色编号无效", "文件长度无效",
    " 无效", "采样库必须包含 8 个槽位", "采样空间不足，请缩短音频或清空其他槽位", "正在初始化内置采样，请保持 USB 与供电…",
    "内置采样初始化完成。", "设备采样库正在写入，请等待完成后重试", "采样区读取或校验失败；请检查设备后手动恢复采样库",
    "采样区仍在校验，请稍后在采样页检查", "请选择不超过 32 MiB 的标准 WAV 文件", "WAV 文件不完整或格式无效",
    "不支持此 WAV 编码，请导出 PCM 或 32 位浮点 WAV", "WAV 仅支持单声道或立体声，采样率 8\u2013192 kHz",
    "WAV 原文件最长 120 秒，请先裁剪后再导入", "请选择有效采样槽",
}


def literals():
    found = set()
    for rel in ("sdk/WebUpdate.js", "sdk/Samples.js"):
        text = open(os.path.join(ROOT, rel), encoding="utf-8").read()
        if rel.endswith("Samples.js"):
            text = text[:text.index("if(typeof document==='undefined')return;")]
        found |= set(re.findall(r"'([^'\n]*[一-鿿][^'\n]*)'", text))
    return found


HARNESS = r"""<!doctype html><meta charset="utf-8"><title>Wren x FM-1 installer test</title><body>
<script>
'use strict';
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function until(test, ms = 8000) { const end = Date.now() + ms; while (Date.now() < end) { try { if (test()) return true; } catch (_) {} await sleep(25); } return false; }
const out = {steps: [], advice: null, phases: null};
let scenario = '';
const step = (name, ok, detail) => out.steps.push({scenario, name, ok: !!ok, detail: detail ? String(detail).slice(0, 400) : ''});
let L, FAKE;

async function open(hash, width, keep) {
  if (!keep) { localStorage.clear(); sessionStorage.clear(); }
  document.querySelectorAll('iframe').forEach(f => f.remove());
  const f = document.createElement('iframe');
  f.style.width = (width || 1200) + 'px'; f.style.height = '900px';
  document.body.append(f);
  await new Promise(r => { f.onload = r; f.src = 'Wren%20%C3%97%20FM-1.html' + (hash ? '#' + hash : ''); });
  const w = f.contentWindow;
  await until(() => w.eval('!!(pkg && stockPkg) || !!fwError || !!stockError'), 20000);
  return {w, d: w.document};
}
function wire(w, opts) {
  const fake = w.eval(FAKE)(Object.assign({images: L.images}, opts));
  Object.defineProperty(w.navigator, 'requestMIDIAccess', {configurable: true, value: async () => { fake.midiRequests++; return fake.access; }});
  const downloads = [];
  w.URL.createObjectURL = blob => { const url = 'blob:test/' + downloads.length; downloads.push({blob, url}); return url; };
  w.URL.revokeObjectURL = () => {};
  w.HTMLAnchorElement.prototype.click = function () { const x = downloads.find(y => y.url === this.href); if (x) x.name = this.download; };
  /* Which package each connect and install was for, and with force or not: M-VAVE's updater acts the same
     on an Open unit either way, so the fake can't see it, and force must go only to stock V15. */
  const U = w.FM1Web.Updater.prototype, connect = U.connect, install = U.install;
  fake.calls = [];
  const note = (what, self, o) => fake.calls.push((self.pkg.product === 'FM-1_015' ? 'v15 ' : '') + what + (o && o.force ? '!' : ''));
  U.connect = function (o) { note('connect', this, o); return connect.call(this, o); };
  U.install = function (o) { note('install', this, o); return install.call(this, o); };
  return {fake, downloads};
}
/* M-VAVE's updater waits 10 s for a stalled FM-1 and 40 s for one that doesn't come back; a test of
   those waits shortens them, in the page's own window, and nothing else. */
function quicker(w, timing) {
  const U = w.FM1Web.Updater;
  w.FM1Web.Updater = class extends U { constructor(a, k, s, t) { super(a, k, s, Object.assign({}, t, timing)); } };
}
const text = (d, id) => d.getElementById(id).textContent;
const shown = (d, id) => !d.getElementById(id).hidden;
function click(d, id) { const el = d.getElementById(id); if (!el || el.disabled || el.hidden) return false; el.click(); return true; }
function tickBox(d, id) { const el = d.getElementById(id); el.checked = true; el.dispatchEvent(new Event('change')); }
function go(d, step) { d.querySelector('[data-go="' + step + '"]').click(); }
const NAME = 'Wren × FM-1';
const look = (d, id, cls) => d.getElementById(id).classList.contains(cls);
const inView = (d, id) => { const e = d.getElementById(id); return !!e && !e.hidden && !e.classList.contains('vh') && e.getClientRects().length > 0; };
const bytesOf = async blob => new Uint8Array(await blob.arrayBuffer());
const same = (a, b) => a.length === b.length && a.every((x, i) => x === b[i]);
const problems = fake => fake.problems.length ? fake.problems.join('; ') : '';
/* The install's done box, as it reads: one line, naming the release the FM-1 restarted on. */
const doneText = d => d.getElementById('iDone').textContent.replace(/\s+/g, ' ').trim();
const DONE = () => 'Installed The FM-1 restarted on ' + NAME + ' ' + L.release + '.';
const TICKS = w => 'render-fm1-done-' + w.eval('FM1_FIRMWARE.package.build_id');

/* A kit as M-VAVE's own writer packs it, of made-up SEA5 blocks, and a bank of several as
   app/samples.c reads one: kit 1, the 288-byte index, the kits after. */
function kit(w, seed, blocks) {
  return w.FM1Samples.pack(blocks.map((n, i) => {
    const data = new w.Uint8Array(n * 228);
    for (let c = 0; c < n; c++) { data.set([1, 0x45, 0x14, 0x5a], c * 228); for (let j = 4; j < 228; j++) data[c * 228 + j] = (seed * 31 + i * 17 + c * 7 + j) & 255; }
    return {name: n ? 'S' + seed + '-' + i : '', frames: n * 320, data};
  }));
}
/* tweak, when given, changes the index before its CRC is taken: an index that passes its own CRC but
   says something else wrong, which only the backup's other checks can catch. */
function bank(w, kits, names, tweak) {
  const index = new w.Uint8Array(288), v = new DataView(index.buffer), at = [0];
  let total = kits[0].length + 288;
  for (let k = 1; k < kits.length; k++) { at.push(total); total += kits[k].length; }
  v.setUint32(0, 0x4c314d46, true); v.setUint32(4, 1, true); v.setUint32(8, total, true);
  v.setUint32(16, new DataView(kits[0].buffer).getUint32(12, true), true); v.setUint32(20, kits.length, true);
  kits.forEach((_, k) => { v.setUint32(32 + k * 16, at[k], true); [...names[k]].forEach((c, i) => { index[36 + k * 16 + i] = c.charCodeAt(0); }); });
  if (tweak) tweak(v, at);
  v.setUint32(12, w.FM1Web.crc32(index), true);
  const b = new w.Uint8Array(total);
  b.set(kits[0], 0); b.set(index, kits[0].length); kits.forEach((x, k) => { if (k) b.set(x, at[k]); });
  return {bank: b, first: kits[0].length};
}
function project(w) {
  const base = new w.Uint8Array(4064);
  for (let i = 0; i < 3836; i++) base[i] = (i * 13) & 127;
  [...'TEST SONG   '].forEach((c, i) => { base[3836 + i] = c.charCodeAt(0); });
  base[3852] = 4;
  return w.FM1Web.tunedProject(base);
}

/* The question, its Yes and the caption under the picture when it was asked, as one line to test and show:
   "question | yes | caption". The question takes the button's place while it's open. */
async function install(d, ms) {
  const cap = text(d, 'iCap');
  if (!click(d, 'install')) return 'Install was not available';
  if (!await until(() => shown(d, 'iConfirm'))) return 'no confirmation';
  const asked = d.querySelector('#iConfirm h3').textContent + ' | ' + d.querySelector('#iYes span').textContent + ' | ' + cap +
    (shown(d, 'iGo') ? ' | the button stayed' : '');
  click(d, 'iYes');
  await until(() => shown(d, 'iDone') || shown(d, 'iErr'), ms || 60000);
  return asked;
}
async function restore(d, ms) {
  if (!click(d, 'restore')) return 'Restore was not available';
  if (!await until(() => shown(d, 'rConfirm'))) return 'no confirmation';
  const title = d.querySelector('#rConfirm h3').textContent;
  click(d, 'rYes');
  await until(() => shown(d, 'rDone') || shown(d, 'rErr'), ms || 90000);
  return title;
}
const ASK = 'Ready for ' + NAME + '?';
async function connected(d, state, ms) {
  click(d, 'connect');
  return until(() => text(d, 'devState') === state, ms || 15000);
}

async function newUser() {
  scenario = 'new user';
  const {w, d} = await open('');
  const {fake} = wire(w, {firmware: {identity: 'FM-1_015', kind: 'stock'}, others: ['IAC Driver Bus 1']});
  step('opens on Welcome, the first step', shown(d, 'p-start') && w.location.hash === '#start', w.location.hash);
  const words = d.body.innerText, said = words + ' ' + w.eval('JSON.stringify([ADVICE, UNIT, INSTALL_NOTE, BACKUP_NOTE, RESTORE_NOTE, RESUME_INSTALL, RESUME_V15, COPY])');
  step('named Wren × FM-1 in its title and footer, Wren in its header, never "for FM-1"', d.title === NAME && d.querySelector('.bar .name').textContent === 'Wren' && d.querySelector('footer .ver p').textContent.startsWith(NAME + ' v') &&
    !/for FM-1/.test(words), d.title + ' / ' + d.querySelector('.bar .name').textContent);
  step('nothing it says tells anyone to install Frank, or names a step past 3', !/install Frank|Frank is installed|step [4-9]/i.test(said) &&
    !/Your kits/.test(d.querySelector('.top').textContent), (said.match(/.{0,40}(install Frank|Frank is installed|step [4-9]).{0,40}/i) || [''])[0]);
  step('the footer credits Worn PK, with no "Single file" line or dataset credit', !/single file/i.test(d.querySelector('footer').textContent) &&
    /Created by Worn PK on Instagram/.test(d.querySelector('footer').textContent) && d.querySelector('footer .art').textContent === 'Art direction by Worn PK, drawn with Claude.' && !/Groove MIDI|Magenta|CC BY/.test(d.querySelector('footer .legal > p').textContent), d.querySelector('footer .legal > p').textContent.slice(0, 200));
  step('not connected: the how-to in pictures, the status picture unplugged, Connect FM-1 in ink', look(d, 'note', 'how') && !look(d, 'st', 'on') &&
    look(d, 'connect', 'ink') && d.getElementById('connect').firstChild.textContent === 'Connect FM-1' && !inView(d, 'devNote'), d.getElementById('note').className);
  step('firmware facts shown: ' + NAME + ', its release as app/screen.c names it, and its build', d.querySelector('#fwSpec dd').textContent === NAME + ' ' + L.release &&
    text(d, 'fwBuild') === L.facts.build_id.slice(0, 16) && text(d, 'fwRelease') === L.release && !/V14/.test(text(d, 'fwSpec')) &&
    d.querySelector('#fwSpec a').href === L.facts.source_url && /===== THIRD_PARTY\.md =====/.test(d.querySelector('footer pre').textContent) &&
    look(d, 'fwSq', 'g') && /pass M-VAVE's own checks/.test(text(d, 'fwState')),
    d.querySelector('#fwSpec dd').textContent + ' / ' + text(d, 'fwBuild'));
  step('the Install picture\'s firmware sheet reads Wren and the release, as the FEEL screen does', [...d.querySelectorAll('#iFig .sheet text')].map(x => x.textContent).join(' ') === 'Wren ' + L.release,
    d.querySelector('#iFig .sheet text').textContent);
  step('the inner notices open with the footer\'s roll-up', d.querySelector('.legal details').open && getComputedStyle(d.querySelector('.legal details > summary')).display === 'none');
  step('connect: stock V15 recognized, nothing written', await connected(d, 'FM-1 connected: stock V15') && !fake.log.some(x => /^(u49|u50|phase)/.test(x)), text(d, 'devState') + ' / ' + fake.log.join(' '));
  step('connected: the status picture plugs in, the how-to cell is hatched, Connect FM-1 says Connected', look(d, 'st', 'on') && look(d, 'note', 'hatch') &&
    look(d, 'connect', 'crt') && d.getElementById('connect').firstChild.textContent === 'Connected' && !inView(d, 'devNote'), d.getElementById('st').className + ' / ' + d.getElementById('note').className);
  step('a plain connect leaves the other MIDI device alone', !fake.log.some(x => x.startsWith('to ')), fake.log.join(' '));
  step('back up: the caption says nothing on stock can be saved, buttons off, picture gray', /Nothing on a stock FM-1 can be saved/.test(text(d, 'bCap')) &&
    d.getElementById('backupKits').disabled && d.getElementById('backupProject').disabled && !look(d, 'bFig', 'on'), text(d, 'bCap'));
  go(d, 'install');
  step('install waits for the backup tick', d.getElementById('install').disabled);
  step('on stock, the box doesn\'t ask for a backup step 2 says can\'t be made', text(d, 'iBackedText') === 'I\'ve saved what I can (step 2)', text(d, 'iBackedText'));
  step('the screen colors: the firmware\'s own sets in its order, Neon picked, before anything is installed', d.querySelectorAll('#iSets input').length === 5 &&
    [...d.querySelectorAll('#iSets .lbl')].map(x => x.textContent).join(' ') === 'Green Neon Phosphor Candy Paper' && picked(d) === 1, d.getElementById('iSets').textContent);
  d.querySelectorAll('#iSets input')[2].click();
  step('a color picked before the install sends nothing yet', picked(d) === 2 && !fake.log.includes('l24'), fake.log.join(' '));
  fake.faults.colorBusy = 3;
  tickBox(d, 'iBacked');
  const title = await install(d);
  step('and goes on once the install is checked, asked again while the FM-1 is busy', fake.dev.color === 2 && fake.log.filter(x => x === 'l24').length === 4 && picked(d) === 2 &&
    fake.log.indexOf('l24') > fake.log.findIndex(x => x.startsWith('flash ')), fake.log.filter(x => /l24|color/.test(x)).join(' ') + ' ' + picked(d));
  step('install over stock asks first, only "Ready for ' + NAME + '?", Install; the caption named the force flash, and the red box over it its risks',
    title === ASK + ' | Install | Stock V15 · The first install goes through M-VAVE\'s force flash' &&
    /Expect to lose everything.*none of it can be backed up.*stop the FM-1 from starting and need a recovery tool.*hasn't been tried on the newer FM-1s/.test(d.querySelector('#p-install .stop').innerText), title);
  step('Install says which FM-1s have the newer chip and that Wren hasn\'t run on one, and The way back names a tool for an FM-1 that won\'t start',
    /0x856014 is the earlier chip and 0xB36014 the newer/.test(text(d, 'p-install')) && /Wren has run on one FM-1, with the earlier chip/.test(text(d, 'p-install')) &&
    /WL82 UBOOT1\.00.*USB cable is the only hardware.*RP2040/s.test(text(d, 'p-back')) && !!d.querySelector('#p-back a[href="https://quixotic7.github.io/MvaveFM1Unbricker/"]'));
  step('install over stock finished', shown(d, 'iDone') && !shown(d, 'iErr'), shown(d, 'iErr') ? d.getElementById('iErr').textContent + ' / ' + fake.log.filter(x => !/^(u17|u48|l[0-9])/.test(x)).concat(['u17 x' + fake.log.filter(x => x === 'u17').length]).join(' ') : '');
  const before = fake.log.slice(0, fake.log.indexOf('phase1'));
  step('took the force path: no capability query or arming before the write', fake.log.includes('phase1') && !before.includes('u49') && !fake.log.some(x => x.startsWith('arm')), fake.log.slice(0, 20).join(' '));
  step('force only for the install over stock', fake.calls.join(' ') === 'connect connect! install!', fake.calls.join(' '));
  step('force probes the other MIDI device too, and still finds the FM-1', fake.log.includes('to IAC Driver Bus 1'), fake.log.filter(x => x.startsWith('to ')).length + ' probes');
  step('updater sent byte for byte', fake.loaders[0] === L.facts.loader_sha256, fake.loaders[0]);
  step('firmware sent byte for byte', fake.written.length === 1 && fake.written[0] === L.facts.flash_sha256, fake.written.join(' '));
  step('the FM-1 runs Wren', fake.dev.fw.identity === L.facts.product && fake.dev.fw.build === L.facts.build_id && !problems(fake), problems(fake));
  step('done, in one line naming the release the FM-1 restarted on, and nothing about kits or KB', doneText(d) === DONE() && !/kit|KB/i.test(text(d, 'iDone')), doneText(d));
  step('device bar says Wren', text(d, 'devState') === 'FM-1 connected: ' + NAME, text(d, 'devState'));
  step('the install\'s caption says it runs this build, the picture shows the lanes', /already runs this build of Wren/.test(text(d, 'iCap')) && look(d, 'iFig', 'gen') &&
    !look(d, 'install', 'reading'), text(d, 'iCap'));
  step('install ticked, and the tab and count follow', d.querySelector('[data-done="install"]').checked && d.querySelector('.step[data-go="install"] .sq') && text(d, 'count') === '1/3', text(d, 'count'));
  step('nothing written to the sample bank', !fake.log.some(x => x === 'l12' || x === 'l13' || x === 'l14'), fake.log.join(' '));
  // The way back.
  go(d, 'back');
  step('restore waits for the backup tick', d.getElementById('restore').disabled);
  tickBox(d, 'rBacked');
  step('the way back says plainly that it erases the kits and projects', /Restoring V15 erases every kit and project on the FM-1/.test(text(d, 'p-back')) &&
    /^This erases every kit and project on the FM-1/.test(d.querySelector('#p-back .stop').innerText) && /erases its kits and projects/.test(text(d, 'rCap')), text(d, 'rCap'));
  click(d, 'restore');
  await until(() => shown(d, 'rConfirm'));
  step('and so does the restore\'s question', /This erases every kit and project on the FM-1/.test(text(d, 'rConfirm')), text(d, 'rConfirm'));
  click(d, 'rNo');
  const t2 = await restore(d);
  step('restore asks first', /stock V15/.test(t2), t2);
  step('restore finished', shown(d, 'rDone') && !shown(d, 'rErr'), shown(d, 'rErr') ? d.getElementById('rErr').textContent : text(d, 'rDone'));
  const arm = fake.log.find(x => x.startsWith('arm'));
  step('armed with V15\'s hash', !!arm && arm.split(' ')[1] === L.facts.stock_sha256.slice(0, 16), arm);
  step('V15 sent byte for byte', fake.written[1] === L.facts.stock_flash_sha256, fake.written.join(' '));
  const factory = w.eval('stockPkg.factory');
  step('the 128 factory voices written', fake.dev.factoryWrites === 32 && same(fake.dev.factory, factory), fake.dev.factoryWrites + ' blocks');
  step('the FM-1 runs V15', fake.dev.fw.identity === 'FM-1_015' && !problems(fake), problems(fake));
  /* Punch list 8, 2026-11-09, on Frank x FM-1's page: stock V15 is back, so Wren isn't installed. */
  step('and the install tick is cleared, the tab and count following', !d.querySelector('[data-done="install"]').checked &&
    !d.querySelector('.step[data-go="install"] .sq') && text(d, 'count') === '0/3' &&
    !JSON.parse(localStorage.getItem(TICKS(w)) || '{}').install, text(d, 'count') + ' ' + localStorage.getItem(TICKS(w)));
  step('the install\'s box went with the restore, and both backup ticks with it', !shown(d, 'iDone') && !d.getElementById('rBacked').checked && !d.getElementById('iBacked').checked);
  tickBox(d, 'rBacked');
  // Already V15: only the voices.
  fake.dev.factory.fill(0); fake.dev.factoryWrites = 0;
  step('restore offers the voices on V15', d.querySelector('#restore span').textContent === 'Restore the factory voices', d.querySelector('#restore span').textContent);
  const t3 = await restore(d);
  step('voices only on V15', /factory voices/.test(t3) && shown(d, 'rDone') && fake.written.length === 2 && fake.dev.factoryWrites === 32 && same(fake.dev.factory, factory), t3 + ' / ' + text(d, 'rDone'));
  step('V15 always with force, as M-VAVE\'s page restores it', fake.calls.slice(3).join(' ') === 'v15 connect! v15 install! v15 connect! v15 install!', fake.calls.join(' '));
}

/* From 1.1 Wren answers as herself. 1.0 answered as M-VAVE's Open V14 does, so an update starts from either. */
const update = () => updating('update', L.facts.product), updateOld = () => updating('from 1.0', 'FM-1_8000014');
async function updating(name, identity) {
  scenario = name;
  const {w, d} = await open('backup');
  const b = bank(w, [kit(w, 1, [3, 2, 1, 1, 0, 1, 1, 2]), kit(w, 2, [2, 2, 0, 0, 0, 0, 1, 1])], ['ONE', 'TWO']), prj = project(w);
  const {fake, downloads} = wire(w, {firmware: {identity, kind: 'open', build: L.facts.other_build_id}, bank: b.bank, first: b.first, kits: 2, multi: true, project: prj});
  const own = identity === L.facts.product;
  step('connect: another build, named as Wren\'s by her own ID, and as Frank, Open or another Wren by the old one', await connected(d, 'FM-1 connected') && text(d, 'devNote').includes(L.facts.other_build_id.slice(0, 16)) &&
    text(d, 'devNote').startsWith('It runs ' + (own ? '' : 'Frank × FM-1, M-VAVE\'s Open firmware or ') + 'another build of ' + NAME + ' ('), text(d, 'devNote'));
  click(d, 'backupKits');
  await until(() => downloads.length === 1 && !w.eval('busy') || shown(d, 'bErr'), 30000);
  const kits = downloads[0] ? await bytesOf(downloads[0].blob) : new Uint8Array();
  step('kits backup: the whole bank, byte for byte, named FM-1 kits backup as KB × FM-1 names it', same(kits, b.bank) && /^FM-1 kits backup \d{4}-\d\d-\d\d \d{4}\.fm1s$/.test(downloads[0].name) && /2 kits/.test(text(d, 'sKits')), (downloads[0] && downloads[0].name) + ' ' + kits.length + ' / ' + b.bank.length + ' ' + text(d, 'sKits') + d.getElementById('bErr').textContent);
  step('and the picture marks the kits file saved, its line naming it', d.querySelector('#bFig .sheet.k').classList.contains('saved') && text(d, 'sKits').includes(downloads[0] && downloads[0].name) &&
    !look(d, 'backupKits', 'reading') && /Check the file arrived in your downloads/.test(text(d, 'bCap')), text(d, 'bCap'));
  click(d, 'backupProject');
  await until(() => downloads.length === 2 && !w.eval('busy') || shown(d, 'bErr'), 30000);
  const file = downloads[1] ? await bytesOf(downloads[1].blob) : new Uint8Array();
  step('project backup: M-VAVE\'s .fm1, byte for byte', same(file, w.FM1Web.projectFile(prj)) && /TEST SONG .*\.fm1$/.test(downloads[1].name), downloads[1] && downloads[1].name);
  step('both backup buttons read as they did before, not still READING', text(d, 'backupKits').startsWith('Back up the kits') && text(d, 'backupProject').startsWith('Back up the project'), text(d, 'backupKits') + ' / ' + text(d, 'backupProject'));
  go(d, 'install');
  fake.dev.color = 3;
  step('over another build, no color is picked, and the page says an update keeps the last one', picked(d) === -1 && /An update keeps the color/.test(text(d, 'iSetNote')), text(d, 'iSetNote'));
  step('on another build, the box asks for the backup', text(d, 'iBackedText') === 'I\'ve backed up (step 2)', text(d, 'iBackedText'));
  tickBox(d, 'iBacked');
  /* Frank × FM-1's KB page holds off while a page here writes firmware: the note goes up for the write
     and comes down after it (Claude's keep of Frank's writing side, 2026-11-22). */
  const notes = [], put = w.localStorage.setItem.bind(w.localStorage);
  w.localStorage.setItem = (k, v) => { if (k === 'fm1-writing') notes.push(JSON.parse(v).what); return put(k, v); };
  const title = await install(d);
  step('the update says it is writing, for Frank × FM-1\'s KB page, and the note is gone after',
    notes.length > 0 && notes.every(x => x === 'install') && await until(() => !w.eval('busy')) && localStorage.getItem('fm1-writing') === null,
    notes.join(' ') + ' / ' + localStorage.getItem('fm1-writing'));
  /* Punch list 12, 2026-11-09: an older saved page offers Update over a newer build too, so the caption before the
     question names the release this page installs; the question stays as settled. */
  step('update asks first, only the question, Update; the caption named this page\'s release over the build on the FM-1',
    title === ASK + ' | Update | Update · Installs ' + NAME + ' ' + L.release + (own ? ' over the build of Wren on the FM-1' : ' over the build on the FM-1. If that\'s Frank or M-VAVE\'s Open firmware, restore V15 first (The way back): going straight over hasn\'t been tried'), title);
  step('update finished', shown(d, 'iDone') && !shown(d, 'iErr'), shown(d, 'iErr') ? d.getElementById('iErr').textContent + ' / ' + fake.log.filter(x => !/^(u17|u48|l[0-9])/.test(x)).concat(['u17 x' + fake.log.filter(x => x === 'u17').length]).join(' ') : '');
  step('it answers as Wren from then on', fake.dev.fw.identity === L.facts.product && L.facts.product === 'FM-1_8973600', fake.dev.fw.identity + ' ' + fake.log.join(' ').slice(0, 200));
  step('the update left the color the FM-1 had, and shows it', fake.dev.color === 3 && !fake.log.some(x => x.startsWith('color')) && picked(d) === 3, picked(d));
  const arm = fake.log.find(x => x.startsWith('arm'));
  step('normal update: capability, then armed with this build', !!arm && arm.split(' ')[1] === L.facts.build_id.slice(0, 16) && fake.log.indexOf('u49') < fake.log.indexOf(arm), fake.log.slice(0, 12).join(' '));
  step('firmware sent byte for byte', fake.written[0] === L.facts.flash_sha256 && fake.loaders[0] === L.facts.loader_sha256 && !problems(fake), fake.written.join(' ') + ' ' + problems(fake));
  step('done, in one line naming the release the FM-1 restarted on', doneText(d) === DONE(), doneText(d));
  step('no force on an update', fake.calls.join(' ') === 'connect connect install', fake.calls.join(' '));
  step('and nothing written to the sample bank', !fake.log.some(x => x === 'l12' || x === 'l13' || x === 'l14'), fake.log.filter(x => /^l1[2-6]$/.test(x)).join(' '));
}

const picked = d => [...d.querySelectorAll('#iSets input')].findIndex(x => x.checked);
async function colors() {
  scenario = 'colors';
  const {w, d} = await open('install');
  const {fake} = wire(w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.build_id}});
  fake.dev.color = 1;
  step('connect shows the color the FM-1 has', await connected(d, 'FM-1 connected: ' + NAME) && picked(d) === 1, picked(d));
  d.querySelectorAll('#iSets input')[4].click();
  await until(() => fake.dev.color === 4 && !w.eval('busy'));
  step('a new color goes on at once, with nothing installed', fake.dev.color === 4 && picked(d) === 4 && /Paper is on the FM-1/.test(text(d, 'iSetNote')) && !fake.log.some(x => x.startsWith('phase')) && !problems(fake), text(d, 'iSetNote'));
  fake.faults.noColors = true;
  d.querySelectorAll('#iSets input')[0].click();
  await until(() => /didn't take/.test(text(d, 'iSetNote')));
  step('a color the FM-1 refuses is said so, and nothing else stops', fake.dev.color === 4 && /didn't take the color/.test(text(d, 'iSetNote')) && !w.eval('busy') && !d.querySelector('#iSets input').disabled, text(d, 'iSetNote'));
}

async function sameBuild() {
  scenario = 'same';
  const {w, d} = await open('install');
  const {fake} = wire(w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.build_id}});
  step('connect: this build', await connected(d, 'FM-1 connected: ' + NAME));
  tickBox(d, 'iBacked');
  step('nothing to install', d.getElementById('install').disabled && /already runs this build/.test(text(d, 'iCap')) && !fake.log.some(x => x.startsWith('phase')), text(d, 'iCap'));
}

/* What a job says goes with the FM-1 it was about (the critic's second finding, 2026-12-29), the button fills while
   it writes, and Escape answers no. */
async function leftovers() {
  scenario = 'leftovers';
  const {w, d} = await open('install');
  const {fake} = wire(w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.other_build_id}});
  await connected(d, 'FM-1 connected');
  tickBox(d, 'iBacked');
  click(d, 'install');
  await until(() => shown(d, 'iConfirm'));
  d.activeElement.dispatchEvent(new w.KeyboardEvent('keydown', {key: 'Escape', bubbles: true}));
  step('Escape closes the question and writes nothing', !shown(d, 'iConfirm') && shown(d, 'iGo') && !fake.log.includes('phase1') && d.activeElement.id === 'install');
  click(d, 'install'); await until(() => shown(d, 'iConfirm')); click(d, 'iYes');
  let fill = '', dark = false;
  const b = d.getElementById('install'), g = () => w.getComputedStyle(b);
  await until(() => { if (/Writing/.test(b.textContent) && b.disabled) { fill = g().backgroundImage; dark = dark || /screen stays dark/.test(text(d, 'iCap')); } return shown(d, 'iDone') || shown(d, 'iErr'); }, 60000);
  step('the button fills with the write, and the caption says the screen stays dark', /linear-gradient/.test(fill) && dark, fill.slice(0, 90) + ' ' + dark);
  step('done, and the backup tick is spent', shown(d, 'iDone') && !d.getElementById('iBacked').checked);
  fake.unplug(); await until(() => /unplugged|not connected|Connect/i.test(text(d, 'connect')) && !w.eval('unit'));
  step('unplugged to play, the page still says it\'s installed', shown(d, 'iDone'));
  const done = k => d.querySelector('[data-done="' + k + '"]').checked;
  tickBox(d, 'iBacked'); tickBox(d, 'rBacked'); if (!done('backup')) d.querySelector('[data-done="backup"]').click();
  step('steps 2 and 3 are ticked', done('backup') && done('install'));
  fake.dev.color = 3;
  fake.dev.fw = {identity: 'FM-1_015', kind: 'stock'}; fake.plugIn();
  step('another FM-1, on stock: no word of the first one\'s install, its backup ticks gone, Install waiting', await connected(d, 'FM-1 connected: stock V15') && !shown(d, 'iDone') && !shown(d, 'iErr') &&
    !d.getElementById('iBacked').checked && !d.getElementById('rBacked').checked && b.disabled, text(d, 'iDone'));
  step('nor its step ticks', !done('backup') && !done('install') && text(d, 'count') === '0/3', text(d, 'count'));
  tickBox(d, 'iBacked'); await install(d);
  step('Neon shows as picked over stock, so it\'s sent, whatever color an earlier Wren left', shown(d, 'iDone') && fake.dev.color === 1 && picked(d) === 1, fake.dev.color + ' ' + picked(d) + text(d, 'iErr'));
  /* The second critic's: after a restore no link is left open, so the page has to watch the port itself. */
  tickBox(d, 'rBacked'); await restore(d);
  step('restored', shown(d, 'rDone'), text(d, 'rErr'));
  fake.unplug(); await until(() => !w.eval('unit'), 2000);
  step('unplugged after a restore, the header says so', w.eval('unplugged') && !/connected:/.test(text(d, 'devState')), text(d, 'devState'));
  fake.dev.fw = {identity: L.facts.product, kind: 'open', build: L.facts.other_build_id}; fake.plugIn();
  step('another FM-1, on other firmware: no "Restored", no ticks', await connected(d, 'FM-1 connected') && !shown(d, 'rDone') && !d.getElementById('rBacked').checked && d.getElementById('restore').disabled, text(d, 'rDone'));
  tickBox(d, 'rBacked'); fake.dev.fw = {identity: L.facts.product, kind: 'open', build: 'f'.repeat(64)}; await restore(d);
  step('firmware that isn\'t what was confirmed: nothing written, and the tick is gone', shown(d, 'rErr') && !shown(d, 'rDone') && !d.getElementById('rBacked').checked, text(d, 'rErr'));
}

async function resume() {
  scenario = 'resume';
  const {w, d} = await open('install');
  const {fake} = wire(w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.other_build_id}, faults: {unplugAfter: 10}, loaderName: 'USB MIDI'});
  await connected(d, 'FM-1 connected');
  tickBox(d, 'iBacked');
  await install(d);
  step('a pulled cable stops the write, with what to do', shown(d, 'iErr') && /dropped during the write/.test(text(d, 'iErr')) && /update mode, Install Wren finishes the write/.test(text(d, 'iErr')), text(d, 'iErr'));
  fake.plugIn();
  step('connect again: update mode, the status picture\'s screen dark', await connected(d, 'FM-1 in update mode') && look(d, 'st', 'on') && look(d, 'st', 'dark') && !look(d, 'iFig', 'lit'), text(d, 'devState') + ' / ' + d.getElementById('st').className);
  click(d, 'install'); await until(() => shown(d, 'iConfirm'));
  step('the question names the one write it mustn\'t finish', /Go on only if it was Wren's install or update that stopped\. After anything else, restore V15 on The way back first\./.test(text(d, 'iConfirm')), text(d, 'iConfirm'));
  click(d, 'iNo');
  const title = await install(d);
  step('finish asks first, Install; the caption named update mode', title === ASK + ' | Install | Update mode · A firmware write didn\'t finish. If it was Wren\'s install or update, Install Wren finishes it. After anything else, restore V15 first (The way back)', title);
  step('the write finishes', shown(d, 'iDone') && fake.written.slice(-1)[0] === L.facts.flash_sha256 && fake.dev.fw.build === L.facts.build_id && !problems(fake), fake.written.join(' ') + ' ' + text(d, 'iErr') + problems(fake));
  step('no force to finish it', fake.calls.join(' ') === 'connect connect install connect connect install', fake.calls.join(' '));

  /* A first install over stock, cut off: finished from update mode, on this page or after a reload, it's still a
     first install, so Neon goes on. After an update that was cut off, the page can't know the color, and says none. */
  for (const reload of [false, true]) {
    let p = await open('install'), f = wire(p.w, {firmware: {identity: 'FM-1_015', kind: 'stock'}, faults: {unplugAfter: 10}, loaderName: 'USB MIDI'}).fake;
    f.dev.color = 3;
    await connected(p.d, 'FM-1 connected: stock V15'); tickBox(p.d, 'iBacked'); await install(p.d);
    if (reload) { p = await open('install', 0, true); f = wire(p.w, {firmware: {identity: 'FM-1_015', kind: 'stock'}, mode: 'loader', loaderName: 'USB MIDI'}).fake; f.dev.color = 3; }
    else f.plugIn();
    const how = reload ? ' after a reload' : '';
    step('a first install cut off, connected again' + how + ': Neon shows as picked', await connected(p.d, 'FM-1 in update mode') && picked(p.d) === 1 && /Goes on with the install/.test(text(p.d, 'iSetNote')), picked(p.d) + ' ' + text(p.d, 'iSetNote'));
    tickBox(p.d, 'iBacked'); click(p.d, 'install'); await until(() => shown(p.d, 'iConfirm'));
    step('and the question still says when not to' + how, /Go on only if it was Wren's install or update that stopped\. After anything else, restore V15 on The way back first\./.test(text(p.d, 'iConfirm')), text(p.d, 'iConfirm')); click(p.d, 'iNo');
    await install(p.d);
    step('and finished' + how + ', Neon is sent', shown(p.d, 'iDone') && f.dev.color === 1 && picked(p.d) === 1, f.dev.color + ' ' + text(p.d, 'iErr'));
    step('and it\'s forgotten once done' + how, p.w.sessionStorage.length === 0);
  }
  const o = await open('install'), g = wire(o.w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.other_build_id}}).fake;
  await connected(o.d, 'FM-1 connected'); tickBox(o.d, 'iBacked'); await install(o.d); const was = shown(o.d, 'iDone');
  g.unplug(); await until(() => !o.w.eval('unit')); g.dev.mode = 'loader'; g.plugIn(); await connected(o.d, 'FM-1 in update mode');
  step('one FM-1 done, then another waiting in update mode: no Installed beside it', was && !shown(o.d, 'iDone') && !o.d.querySelector('[data-done="install"]').checked, was + text(o.d, 'devState') + text(o.d, 'iDone'));
  const q = await open('install'), e = wire(q.w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.other_build_id}, mode: 'loader', loaderName: 'USB MIDI'}).fake;
  e.dev.color = 3;
  await connected(q.d, 'FM-1 in update mode'); const none = picked(q.d); tickBox(q.d, 'iBacked'); await install(q.d);
  step('any other write cut off: no color shows as picked, and the FM-1 keeps its own', none === -1 && shown(q.d, 'iDone') && e.dev.color === 3 && picked(q.d) === 3, none + ' ' + e.dev.color + text(q.d, 'iErr'));

  /* A restore over V16 or other firmware that's cut off: that firmware is still there, so Wren can't finish it,
     on this page or after a reload. */
  const KEY = 'wren-fm1-finish-v15';
  for (const id of ['FM-1_016', 'SOMEONE_ELSE']) for (const reload of [false, true]) {
    const name = id + (reload ? ' after a reload' : ''), over = {firmware: {identity: id, kind: 'stock'}, loaderName: 'USB MIDI'};
    let r = await open('back'), z = wire(r.w, {...over, faults: {unplugAfter: 10}}).fake;
    await connected(r.d, id === 'FM-1_016' ? 'FM-1 connected: stock V16' : 'FM-1 connected: other firmware'); tickBox(r.d, 'rBacked'); await restore(r.d);
    step(name + ': a cut-off restore is remembered', shown(r.d, 'rErr') && r.w.sessionStorage.getItem(KEY) === '1', text(r.d, 'rErr'));
    if (reload) { r = await open('back', 0, true); z = wire(r.w, {...over, mode: 'loader'}).fake; } else z.plugIn();
    await connected(r.d, 'FM-1 in update mode'); go(r.d, 'install'); tickBox(r.d, 'iBacked');
    step(name + ': Wren can\'t finish it, and the caption says what does', r.d.getElementById('install').disabled && /V15 restore didn't finish\. Restore original V15 finishes it/.test(text(r.d, 'iCap')), text(r.d, 'iCap'));
    go(r.d, 'back'); tickBox(r.d, 'rBacked'); click(r.d, 'restore'); await until(() => shown(r.d, 'rConfirm'));
    step(name + ': the question before finishing V15 says what it can\'t put back', /If it ran V16 or other firmware, this page can't put that back, and presets/.test(text(r.d, 'rConfirm')), text(r.d, 'rConfirm')); click(r.d, 'rNo');
    await restore(r.d);
    step(name + ': the restore finishes, and then Wren can go on', /Wren can go on now.*garbled/.test(text(r.d, 'rDone')) && z.dev.fw.identity === 'FM-1_015' && r.w.sessionStorage.getItem(KEY) === null && !problems(z), text(r.d, 'rErr') + text(r.d, 'rDone') + problems(z));
    go(r.d, 'install'); tickBox(r.d, 'iBacked'); step(name + ': Install is live again', !r.d.getElementById('install').disabled);
  }
}

/* The updater answering with its tagged name, as on the unit on 2026-10-27 (Frank x FM-1 1.0 to 1.1 beta 1):
   the update finishes, and a write stopped by a pulled cable finishes from update mode, both without force.
   updaterFor in page/generate.js is what makes them; with it taken out, 4 of these 5 fail. */
async function tagged() {
  scenario = 'tagged updater';
  let {w, d} = await open('install');
  let {fake} = wire(w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.other_build_id}, taggedLoader: true});
  await connected(d, 'FM-1 connected');
  tickBox(d, 'iBacked');
  await install(d);
  step('update with the updater answering ota-FM1C_ and the build: finished', shown(d, 'iDone') && !shown(d, 'iErr') && fake.written.slice(-1)[0] === L.facts.flash_sha256 && fake.dev.fw.build === L.facts.build_id && !problems(fake),
    (shown(d, 'iErr') ? text(d, 'iErr') : '') + ' ' + fake.log.filter(x => !/^(u17|u48|l[0-9])/.test(x)).slice(0, 14).join(' '));
  step('and without force', fake.calls.join(' ') === 'connect connect install', fake.calls.join(' '));
  ({w, d} = await open('install'));
  ({fake} = wire(w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.other_build_id}, taggedLoader: true, faults: {unplugAfter: 10}, loaderName: 'USB Composite Device'}));
  await connected(d, 'FM-1 connected');
  tickBox(d, 'iBacked');
  await install(d);
  fake.plugIn();
  step('connect again to the tagged updater: update mode, not another firmware', await connected(d, 'FM-1 in update mode'), text(d, 'devState') + ' / ' + text(d, 'devNote'));
  await install(d);
  step('and the write finishes from there', shown(d, 'iDone') && fake.written.slice(-1)[0] === L.facts.flash_sha256 && fake.dev.fw.build === L.facts.build_id && !problems(fake), text(d, 'iErr') + ' ' + problems(fake));
  step('no force to finish it', fake.calls.join(' ') === 'connect connect install connect connect install', fake.calls.join(' '));
}

async function errors() {
  scenario = 'errors';
  const other = {identity: L.facts.product, kind: 'open', build: L.facts.other_build_id};
  let p, f;
  p = await open('install'); f = wire(p.w, {firmware: other, faults: {refuseArm: true}});
  await connected(p.d, 'FM-1 connected'); tickBox(p.d, 'iBacked'); await install(p.d);
  step('refused package: nothing written', /turned this firmware down/.test(text(p.d, 'iErr')) && /then install Wren\./.test(text(p.d, 'iErr')) &&
    !f.fake.log.some(x => x.startsWith('phase')) && f.fake.dev.fw.build === L.facts.other_build_id, text(p.d, 'iErr'));

  p = await open('install'); f = wire(p.w, {firmware: other, faults: {noIdentity: true}});
  click(p.d, 'connect'); await until(() => text(p.d, 'devState') === 'Couldn\'t connect', 20000);
  step('no answer', /didn't answer/.test(text(p.d, 'devNote')), text(p.d, 'devNote'));
  step('and the header says so in words, in place of the how-to, a red cross in the status picture\'s gap', inView(p.d, 'devNote') && look(p.d, 'note', 'words') &&
    look(p.d, 'note', 'bad') && look(p.d, 'st', 'bad') && !look(p.d, 'st', 'on') && p.d.getElementById('connect').firstChild.textContent === 'Connect FM-1',
    p.d.getElementById('note').className + ' / ' + p.d.getElementById('st').className);

  p = await open('install'); f = wire(p.w, {firmware: other, unplugged: true});
  click(p.d, 'connect'); await until(() => text(p.d, 'devState') === 'Couldn\'t connect', 20000);
  step('no ports', /doesn't see the FM-1/.test(text(p.d, 'devNote')), text(p.d, 'devNote'));

  p = await open('install'); f = wire(p.w, {firmware: other, faults: {wrongBuild: true}});
  await connected(p.d, 'FM-1 connected'); tickBox(p.d, 'iBacked'); await install(p.d);
  step('wrong build after the write', /doesn't report the firmware this page sent/.test(text(p.d, 'iErr')), text(p.d, 'iErr'));

  p = await open('install'); f = wire(p.w, {firmware: other, capState: 1});
  click(p.d, 'connect'); await until(() => text(p.d, 'devState') === 'Couldn\'t connect', 20000);
  step('busy updater', /busy with another update/.test(text(p.d, 'devNote')), text(p.d, 'devNote'));

  p = await open('back'); f = wire(p.w, {firmware: {identity: 'FM-1_015', kind: 'stock'}, faults: {refuseVoices: true}});
  await connected(p.d, 'FM-1 connected: stock V15'); tickBox(p.d, 'rBacked'); await restore(p.d);
  step('refused voices', /turned the factory voices down/.test(text(p.d, 'rErr')), text(p.d, 'rErr'));

  p = await open('install'); f = wire(p.w, {firmware: {identity: 'SOMEONE_ELSE', kind: 'unknown'}});
  step('unknown firmware: shown, in words in the header, the screen lit without the lanes', await connected(p.d, 'FM-1 connected: other firmware') &&
    inView(p.d, 'devNote') && /SOMEONE_ELSE/.test(text(p.d, 'devNote')) && look(p.d, 'st', 'alien') && !look(p.d, 'iFig', 'on'), text(p.d, 'devState') + ' / ' + text(p.d, 'devNote'));
  tickBox(p.d, 'iBacked');
  step('unknown firmware: no install, the way back first', p.d.getElementById('install').disabled &&
    text(p.d, 'iCap') === 'Other firmware · Coming from someone else\'s custom firmware? Go back to stock V15 first (The way back), then install Wren', text(p.d, 'iCap'));
  const v = await open('install'); wire(v.w, {firmware: {identity: 'FM-1_016', kind: 'unknown'}});
  step('stock V16: named for what it is, not as someone\'s custom firmware, and nothing installs over it', await connected(v.d, 'FM-1 connected: stock V16') && !/custom/.test(text(v.d, 'iCap') + text(v.d, 'devNote')) &&
    /hasn't been tried/.test(text(v.d, 'iCap')) && !!([...v.d.querySelectorAll('#p-install summary')].find(x => x.textContent === 'V15 and V16')), text(v.d, 'devState') + ' ' + text(v.d, 'iCap'));
  tickBox(v.d, 'iBacked'); step('Install stays off', v.d.getElementById('install').disabled);
  go(v.d, 'back'); tickBox(v.d, 'rBacked'); click(v.d, 'restore'); await until(() => shown(v.d, 'rConfirm'));
  step('and the question before V15 says it\'s untried, and that V16 won\'t come back from here', /hasn't been tried here, and presets.*garbled.*can't put V16 back/.test(text(v.d, 'rConfirm')), text(v.d, 'rConfirm'));
  p = await open('install'); f = wire(p.w, {firmware: {identity: 'SOMEONE_ELSE', kind: 'unknown'}}); await connected(p.d, 'FM-1 connected: other firmware');
  go(p.d, 'back'); tickBox(p.d, 'rBacked'); click(p.d, 'restore'); await until(() => shown(p.d, 'rConfirm'));
  step('other firmware: the question before V15 says what can come out garbled', /Presets, sounds or fonts can come out garbled\. This page can't put that firmware back/.test(text(p.d, 'rConfirm')), text(p.d, 'rConfirm')); click(p.d, 'rNo');
  go(p.d, 'backup');
  step('and the backup caption names what can send its kits and project', text(p.d, 'bCap') === 'Other firmware · Only Wren, Frank and M-VAVE\'s Open firmware can send the kits and project', text(p.d, 'bCap'));

  p = await open('install'); f = wire(p.w, {firmware: other});
  Object.defineProperty(p.w.navigator, 'userAgent', {configurable: true, get: () => 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/152.0.0.0 Safari/537.36'});
  click(p.d, 'connect'); await sleep(200);
  step('Chrome 152 on a Mac refused before MIDI', /Chrome 152/.test(text(p.d, 'devNote')) && f.fake.midiRequests === 0, text(p.d, 'devNote'));

  p = await open('install'); f = wire(p.w, {firmware: other, faults: {stayGoneAfterPhase1: true}});
  quicker(p.w, {reconnect: 2500});
  await connected(p.d, 'FM-1 connected'); tickBox(p.d, 'iBacked'); await install(p.d);
  step('no reconnect after the restart', /didn't come back/.test(text(p.d, 'iErr')) && /update mode, Install Wren finishes/.test(text(p.d, 'iErr')), text(p.d, 'iErr'));

  p = await open('install'); f = wire(p.w, {firmware: other, faults: {stallAfter: 5}});
  quicker(p.w, {idle: 1500});
  await connected(p.d, 'FM-1 connected'); tickBox(p.d, 'iBacked'); await install(p.d);
  step('stalled before update mode: install again', /stopped asking/.test(text(p.d, 'iErr')) && /If not, install again/.test(text(p.d, 'iErr')) && f.fake.dev.mode === 'app', text(p.d, 'iErr'));

  p = await open('back'); f = wire(p.w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.build_id}, faults: {unplugAfter: 10}});
  await connected(p.d, 'FM-1 connected: ' + NAME); tickBox(p.d, 'rBacked'); await restore(p.d);
  step('a restore cut short points back to the restore', /dropped during the write/.test(text(p.d, 'rErr')) && /Restore original V15 finishes the write/.test(text(p.d, 'rErr')), text(p.d, 'rErr'));

  p = await open('install'); wire(p.w, {firmware: other});
  Object.defineProperty(p.w.navigator, 'requestMIDIAccess', {configurable: true, value: async () => { throw new p.w.DOMException('denied', 'NotAllowedError'); }});
  click(p.d, 'connect'); await until(() => text(p.d, 'devState') === 'Couldn\'t connect');
  step('MIDI denied', /needs permission/.test(text(p.d, 'devNote')), text(p.d, 'devNote'));

  p = await open('backup');
  const b = bank(p.w, [kit(p.w, 3, [1, 1, 1, 1, 1, 1, 1, 1]), kit(p.w, 4, [2, 1, 0, 0, 0, 0, 1, 1])], ['A', 'B']);
  f = wire(p.w, {firmware: other, bank: b.bank, first: b.first, kits: 2, multi: true, faults: {corruptRead: b.bank.length - 100}});
  await connected(p.d, 'FM-1 connected'); click(p.d, 'backupKits');
  await until(() => shown(p.d, 'bErr') || f.downloads.length, 30000);
  step('a kit read wrong is not saved', shown(p.d, 'bErr') && /don't pass their own check/.test(text(p.d, 'bErr')) && f.downloads.length === 0, text(p.d, 'bErr'));

  /* The index after kit 1, read wrong three ways that every kit's own CRC misses: a name byte changed in
     transit (its CRC), a place that passes the CRC but isn't where the kit is, and a kit 1 CRC that
     names another first kit. Each backup must be refused, with nothing saved. */
  const bad = [
    ['an index byte read wrong', null, kits => ({faults: {corruptRead: kits.first + 52}})],
    ['an index placing kit 2 where it isn\'t', (v, at) => v.setUint32(48, at[1] + 228, true), () => ({})],
    ['an index naming another kit 1', v => v.setUint32(16, v.getUint32(16, true) ^ 1, true), () => ({})],
  ];
  for (const [name, tweak, extra] of bad) {
    p = await open('backup');
    const b2 = bank(p.w, [kit(p.w, 5, [1, 1, 1, 1, 1, 1, 1, 1]), kit(p.w, 6, [2, 1, 0, 0, 0, 0, 1, 1])], ['A', 'B'], tweak);
    f = wire(p.w, Object.assign({firmware: other, bank: b2.bank, first: b2.first, kits: 2, multi: true}, extra(b2)));
    await connected(p.d, 'FM-1 connected'); click(p.d, 'backupKits');
    await until(() => shown(p.d, 'bErr') || f.downloads.length, 30000);
    step(name + ': the backup is refused, not saved', shown(p.d, 'bErr') && /don't pass their own check/.test(text(p.d, 'bErr')) && f.downloads.length === 0,
      text(p.d, 'bErr') || text(p.d, 'sKits'));
  }
}

async function confirms() {
  scenario = 'confirms';
  let p = await open('back'), f = wire(p.w, {firmware: {identity: 'FM-1_015', kind: 'stock'}});
  await connected(p.d, 'FM-1 connected: stock V15'); tickBox(p.d, 'rBacked');
  click(p.d, 'restore');
  step('restore asks', shown(p.d, 'rConfirm'));
  click(p.d, 'connect'); await until(() => text(p.d, 'devState') === 'FM-1 connected: stock V15' && !p.w.eval('busy'));
  step('a new connect closes the question', !shown(p.d, 'rConfirm'));
  click(p.d, 'restore');
  f.fake.dev.fw = {identity: L.facts.product, kind: 'open', build: L.facts.build_id};        // the FM-1 changes behind the page's back
  click(p.d, 'rYes');
  await until(() => shown(p.d, 'rErr') || shown(p.d, 'rDone'), 20000);
  step('a restore writes only to what it asked about', /something different/.test(text(p.d, 'rErr')) && !f.fake.log.some(x => /^(phase|arm)/.test(x)) &&
    text(p.d, 'devState') === 'FM-1 connected: ' + NAME, text(p.d, 'rErr') + ' / ' + text(p.d, 'devState'));

  p = await open('install'); f = wire(p.w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.other_build_id}});
  await connected(p.d, 'FM-1 connected'); tickBox(p.d, 'iBacked'); click(p.d, 'install');
  f.fake.dev.fw.build = 'ab'.repeat(32);
  click(p.d, 'iYes'); await until(() => shown(p.d, 'iErr') || shown(p.d, 'iDone'), 20000);
  step('an install writes only to the build it asked about', /something different/.test(text(p.d, 'iErr')) && !f.fake.log.some(x => /^(phase|arm)/.test(x)), text(p.d, 'iErr'));
  click(p.d, 'connect'); await until(() => text(p.d, 'devState') === 'FM-1 connected' && !p.w.eval('busy'));
  click(p.d, 'install');
  const box = p.d.getElementById('iBacked'), calls = f.fake.calls.length;
  box.checked = false; box.dispatchEvent(new Event('change'));
  click(p.d, 'iYes'); await sleep(300);
  step('Yes after unticking the backup does nothing', !shown(p.d, 'iConfirm') && f.fake.calls.length === calls && !p.w.eval('busy'), f.fake.calls.join(' '));
}

/* The rail: two tabs, then the hatched cell, Next and the count. Next opens the step after it, from its top,
   without ticking anything; it lights in the app's color once the step's tick is checked, and Play and The
   way back hatch its cell. The way back, at the foot of every step, opens its step from its top too. The ticks
   belong to this page's firmware build, and a visitor lands on the first unticked step, then on Play. */
/* Play: every screen its moves show is inlined and every inlined screen is used, every control exists, every white
   box holds something that changed; an opened move plays on the faceplate, and leaving Play stops it. */
async function playSteps() {
  scenario = 'play';
  const {w, d} = await open('play');
  const names = w.eval('[...new Set(STEPS.flatMap(s => [s.start, ...s.f.map(f => f.img).filter(Boolean)]))]'), S = w.eval('SHOTS'), shots = Object.keys(S);
  step('every screen the moves show is inlined, and every inlined screen is used', names.length > 0 && names.every(n => shots.includes(n)) && shots.every(n => names.includes(n)) &&
    shots.every(n => S[n].startsWith('data:image/png;base64,')), names.length + ' used, ' + shots.length + ' inlined');
  const steps = w.eval('STEPS'), geo = w.eval('GEO');
  step('every move is on a control the drawing has', steps.every(s => s.f.every(f => f.k === 'do' ? f.t.length > 0 : geo[f.c]) && s.also.every(c => geo[c])), Object.keys(geo).length + ' controls');
  const px = {};
  for (const n of names) {
    const im = new w.Image(); im.src = S[n]; await im.decode();
    const c = d.createElement('canvas'); c.width = c.height = 240;
    const x = c.getContext('2d'); x.drawImage(im, 0, 0); px[n] = new Uint32Array(x.getImageData(0, 0, 240, 240).data.buffer);
  }
  const still = [];
  steps.forEach((s, i) => { let was = s.start; s.f.forEach((f, j) => {
    if (!f.img) return;
    (f.box || []).forEach(b => {
      let hit = false;
      for (let y = b[1]; y < b[1] + b[3]; y++) for (let x = b[0]; x < b[0] + b[2]; x++) hit = hit || px[was][y * 240 + x] !== px[f.img][y * 240 + x];
      if (!hit) still.push(i + '.' + (j + 1) + ' ' + b);
    });
    was = f.img;
  }); });
  step('every white box holds something that changed', !still.length, still.join('; '));
  const on = () => d.getElementById('scr').getAttribute('href'), rolls = d.querySelectorAll('#p-play details[data-step]');
  step('a fold-out for every move, the first open and playing', rolls.length === steps.length && rolls[0].open && (on() === S.rows || on() === S.key1), rolls.length + ' of ' + steps.length);
  const sus = [...rolls].findIndex(r => /^Suspend/.test(r.querySelector('summary').textContent)), before = S[steps[sus].start];
  rolls[sus].open = true;
  const started = await until(() => on() === before, 2000), changed = await until(() => on() === S.sus1, 8000);
  step('an opened move plays: SUS starts from no chord, then shows the first sus chord', started && changed && !rolls[0].open &&
    d.querySelector('#fpFig [data-c="b1"]').classList.contains('open') && d.querySelector('#fpFig [data-c="w1"]').classList.contains('open') && /Asus2/.test(text(d, 'fpCap')), text(d, 'fpCap'));
  /* What a move leaves behind (found 2026-12-29: opening Every pattern left the last move playing). */
  const all = [...d.querySelectorAll('#moves details')], lists = all.filter(x => !x.dataset.step), fig = d.getElementById('fpFig');
  const atRest = () => w.eval('playTimers.length') === 0 && on() === S.rows && !fig.querySelector('.c.on, .c.open, .c.fxk') &&
    !d.querySelector('#ov > *, #boxes > *') && /Wren on the FM-1.s screen/.test(text(d, 'fpCap'));
  const plays = i => w.eval('playing') === i && w.eval('playTimers.length') > 0 && !/Wren on the FM-1.s screen/.test(text(d, 'fpCap')) &&
    [...fig.querySelectorAll('.c.on')].map(g => g.dataset.c).sort().join() === [...new Set(steps[i].f.map(f => f.c).filter(Boolean))].sort().join() &&
    d.querySelectorAll('#ov > .gs').length === steps[i].f.length;
  const lit = () => until(() => fig.querySelector('.c.open'), 4000), bad = [];
  for (const l of lists) {
    rolls[sus].open = true; await until(() => plays(sus), 1000); const was = await lit();
    l.querySelector('summary').click(); await sleep(60);
    if (!was || !atRest()) bad.push(l.querySelector('summary').textContent);
  }
  await sleep(1500);
  step('opening an item with no animation stops the last one, and the drawing goes back to rest', lists.length === 5 && !bad.length && atRest(), lists.length + ' items; still playing: ' + bad.join(', '));
  rolls[3].querySelector('summary').click(); await until(() => plays(3), 1000); await lit();
  rolls[3].querySelector('summary').click(); await sleep(60);
  step('closing the open move does too', atRest() && !all.some(x => x.open), text(d, 'fpCap'));
  for (const x of all) x.querySelector('summary').click();
  rolls[9].querySelector('summary').click();
  step('clicking through every item at once leaves only the last one open and playing', await until(() => plays(9), 1000) && (await sleep(200), plays(9)) && all.filter(x => x.open).length === 1);
  lists[1].open = true; await sleep(60);
  go(d, 'start'); go(d, 'play'); await sleep(60);
  step('leaving Play with a list open and coming back finds the drawing at rest', atRest() && lists[1].open);
  rolls[5].open = true; await until(() => plays(5), 1000);
  go(d, 'start');
  step('leaving Play stops it', w.eval('playTimers.length') === 0 && !w.eval('playOn'));
  go(d, 'play');
  step('coming back plays the open move from its start', plays(5) && on() === S[steps[5].start]);
}

async function nextSteps() {
  scenario = 'next';
  let {w, d} = await open('');
  /* Short, so the foot of a step is well below the top of the next one. */
  w.frameElement.style.height = '420px';
  await sleep(30);
  const b = d.getElementById('next'), tabs = [...d.querySelectorAll('.top .step')];
  step('four tabs, Welcome, Back up, Install and Play', tabs.map(t => t.textContent).join(' | ') === '01Welcome | 02Back up | 03Install | 04Play', tabs.map(t => t.textContent).join(' | '));
  const box = el => el.getBoundingClientRect(), rest = d.querySelector('.top > .rest');
  const r = box(rest), last = box(tabs[3]), nx = box(d.getElementById('nx')), cell = box(tabs[0]);
  step('the rail\'s cells after them are one hatched cell, from the last tab to Next, as tall as the tabs', Math.abs(r.left - last.right) <= 1 && Math.abs(r.right - nx.left) <= 1 &&
    Math.abs(r.top - cell.top) <= 1 && Math.abs(r.height - cell.height) <= 1 && /repeating-linear-gradient/.test(getComputedStyle(rest).backgroundImage),
    'tab 4 ends ' + Math.round(last.right) + ', the cell ' + Math.round(r.left) + ' to ' + Math.round(r.right) + ', Next from ' + Math.round(nx.left));
  step('on a wide screen the tabs don\'t scroll, and the row never fades', !d.querySelector('.top .steps').classList.contains('more') &&
    getComputedStyle(d.querySelector('.top .steps')).display === 'contents');
  step('step 1: Next is named for step 2, unlit', b.firstChild.textContent === 'Next: Back up' && shown(d, 'p-start') && !look(d, 'nx', 'none') && !b.disabled && !look(d, 'next', 'acc'), b.textContent);
  w.scrollTo(0, d.documentElement.scrollHeight);
  b.click();
  let top = d.getElementById('p-backup').getBoundingClientRect().top;
  step('and opens it from its top, the tab marking it', shown(d, 'p-backup') && !shown(d, 'p-start') && top >= 0 && top < 200 &&
    tabs[1].getAttribute('aria-current') === 'step' && d.activeElement === d.querySelector('#p-backup h1') && w.location.hash === '#backup',
    'top ' + Math.round(top) + ', focus on ' + d.activeElement.tagName + ', ' + w.location.hash);
  b.click();
  step('Install comes after Back up', shown(d, 'p-install') && b.firstChild.textContent === 'Next: Play', b.textContent);
  b.click();
  step('Play, the last step, hatches Next', shown(d, 'p-play') && look(d, 'nx', 'none') && b.disabled && getComputedStyle(b).display === 'none');
  step('Next ticks nothing', !d.querySelectorAll('[data-done]:checked').length && !d.querySelector('.step.done') && text(d, 'count') === '0/3', text(d, 'count'));
  w.scrollTo(0, d.documentElement.scrollHeight);
  d.querySelector('.cta [data-go="back"]').click();
  top = d.getElementById('p-back').getBoundingClientRect().top;
  step('The way back, at the foot, opens its step from its top, marked as current, Next hatched', shown(d, 'p-back') && !shown(d, 'p-play') && top >= 0 && top < 200 &&
    d.querySelector('.cta [data-go="back"]').getAttribute('aria-current') === 'step' && !d.querySelector('.step[aria-current]') && look(d, 'nx', 'none') &&
    d.activeElement === d.querySelector('#p-back h1'), 'top ' + Math.round(top));
  w.location.hash = '#backup';
  step('the address opens a step too', await until(() => shown(d, 'p-backup') && !shown(d, 'p-back'), 2000));
  /* Next lights once the step's tick is checked, the tab gets its square and the count moves. */
  const tick = d.querySelector('[data-done="backup"]');
  tick.checked = true; tick.dispatchEvent(new Event('change'));
  step('ticking a step lights Next, squares its tab and moves the count', look(d, 'next', 'acc') && d.querySelector('.step[data-go="backup"] .sq') && text(d, 'count') === '1/3', text(d, 'count'));
  /* The ticks belong to this page's firmware build (Frank x FM-1's rule, 2026-11-08): the same page opened again
     has them back, and another build's ticks, Frank x FM-1's own name for this build's included, tick nothing here. */
  const key = TICKS(w), build = w.eval('FM1_FIRMWARE.package.build_id');
  step('the tick is kept under this build\'s own name', (JSON.parse(localStorage.getItem(key) || '{}') || {}).backup === true, key);
  localStorage.setItem('render-fm1-done-0123456789abcdef', JSON.stringify({backup: true, install: true}));
  localStorage.setItem('fm1page-done-' + build, JSON.stringify({backup: true, install: true}));
  localStorage.setItem('fm1page-done', JSON.stringify({start: true, backup: true, install: true, kit: true}));
  let again = await open('', 1200, true);
  const ticked = k => again.d.querySelector('[data-done="' + k + '"]').checked;
  step('opened again, this build keeps its tick, and no other build\'s or Frank x FM-1\'s count here', ticked('backup') && !ticked('install') && text(again.d, 'count') === '1/3',
    text(again.d, 'count'));
  step('and it lands on the first unticked step', shown(again.d, 'p-start') && again.w.location.hash === '#start', again.w.location.hash);
  localStorage.setItem(key, JSON.stringify({start: true, backup: true}));
  again = await open('', 1200, true);
  step('with Welcome and Back up ticked it lands on Install', shown(again.d, 'p-install') && text(again.d, 'count') === '2/3', again.w.location.hash);
  localStorage.setItem(key, JSON.stringify({start: true, backup: true, install: true}));
  again = await open('', 1200, true);
  step('with all three ticked it lands on Play, the last', shown(again.d, 'p-play') && text(again.d, 'count') === '3/3', again.w.location.hash + ' ' + text(again.d, 'count'));
  localStorage.removeItem(key);
  again = await open('kit', 1200, true);
  step('an address naming one of Frank\'s steps lands on the first unticked step', shown(again.d, 'p-start') && again.w.location.hash === '#start', again.w.location.hash);
}

/* Another page on the same FM-1 (punch list item 1, 2026-11-09, found on Frank x FM-1's page). Every page's
   MIDI link hears every reply the FM-1 sends, and M-VAVE's Link (sdk/WebUpdate.js) stops for good once 32 pile
   up unread. This page backs up, which leaves its library link open and idle; another page's library, M-VAVE's
   Library as Frank x FM-1's pages and M-VAVE's own run it, then reads the FM-1 forty times beside it. This
   page backs up again, on the link it kept. And a transfer that meets the error anyway connects the library
   again, once, and finishes. */
async function anotherPage() {
  scenario = 'another page';
  const {w, d} = await open('backup');
  const b = bank(w, [kit(w, 11, [2, 1, 1, 1, 0, 1, 1, 1]), kit(w, 12, [1, 1, 0, 0, 0, 0, 1, 1])], ['OLD', 'TWO']);
  const {fake, downloads} = wire(w, {firmware: {identity: L.facts.product, kind: 'open', build: L.facts.build_id}, bank: b.bank, first: b.first, kits: 2, multi: true});
  await connected(d, 'FM-1 connected: ' + NAME);
  const backup = async n => { click(d, 'backupKits'); await until(() => downloads.length === n && !w.eval('busy') || shown(d, 'bErr'), 30000); return downloads[n - 1] ? bytesOf(downloads[n - 1].blob) : new Uint8Array(); };
  const connects = () => fake.log.filter(x => x === 'l0').length;
  step('a first backup leaves this page\'s library link open and idle', same(await backup(1), b.bank) && w.eval('!!(library && library.link && !library.link.lost)'), text(d, 'bErr'));
  const lib = new w.FM1Web.Library(fake.access);
  let read = '';
  try { await lib.connect(); for (let i = 0; i < 40; i++) await lib.query(11); } catch (e) { read = String(e && e.message || e); }
  step('another page\'s library reads the FM-1 forty times beside it, and this page\'s idle link piles up 32 replies and M-VAVE\'s error',
    !read && w.eval('library.link.queue.length') === 32 && w.eval('!!library.link.error'),
    read || 'queue ' + w.eval('library.link.queue.length') + ', error ' + w.eval('String(library.link.error && library.link.error.message)'));
  const before = connects(), got = await backup(2);
  step('then this page backs up again, byte for byte', !shown(d, 'bErr') && same(got, b.bank), text(d, 'bErr') || got.length + ' bytes');
  step('on the link it kept, without connecting again', connects() === before, (connects() - before) + ' more library connects');
  /* A flood during a transfer, after the page emptied the link: the transfer's first query meets M-VAVE's error. */
  const FLOOD = w.eval("ADVICE.find(a => /more replies than expected/.test(a[1]))[0]"), Q = w.FM1Web.Library.prototype.query;
  let flooded = 0;
  w.FM1Web.Library.prototype.query = function (...args) { if (!flooded++ && this.link) this.link.error = new w.Error(FLOOD); return Q.apply(this, args); };
  const before2 = connects(), again = await backup(3);
  w.FM1Web.Library.prototype.query = Q;
  step('a transfer that meets the error anyway connects the library again, once, and finishes, byte for byte', !shown(d, 'bErr') && same(again, b.bank) && connects() === before2 + 1,
    (text(d, 'bErr') || again.length + ' bytes') + ', ' + (connects() - before2) + ' more library connects');
  step('and nothing the FM-1 couldn\'t read', !problems(fake), problems(fake));
}

async function phone() {
  scenario = 'phone';
  const {w, d} = await open('', 375);
  Object.defineProperty(w.navigator, 'requestMIDIAccess', {configurable: true, value: undefined});
  w.eval('render()');
  step('the header says installing needs a computer, in place of the how-to, the status picture and Connect FM-1', look(d, 'top', 'nomidi') && d.getElementById('connect').hidden &&
    inView(d, 'cant') && /can't install Wren/.test(text(d, 'cant')) && /Chrome on a Mac or PC/.test(text(d, 'cant')) && !inView(d, 'note') && !inView(d, 'st') && inView(d, 'next'), text(d, 'cant'));
  const row = d.querySelector('.top .steps');
  const masked = () => getComputedStyle(row).maskImage !== 'none' || getComputedStyle(row).webkitMaskImage !== 'none';
  step('the four tabs fit, so the row neither scrolls nor fades, and the hatched cell and the count aren\'t shown', row.scrollWidth <= row.clientWidth && !row.classList.contains('more') && !masked() &&
    getComputedStyle(d.querySelector('.top > .rest')).display === 'none' && getComputedStyle(d.querySelector('.top > .stub')).display === 'none', row.scrollWidth + ' wide in ' + row.clientWidth);
  for (const s of ['backup', 'install', 'back']) {
    go(d, s);
    step('and the ' + s + ' caption says so', /Needs Chrome on a Mac or PC/.test(text(d, {backup: 'bCap', install: 'iCap', back: 'rCap'}[s])), text(d, {backup: 'bCap', install: 'iCap', back: 'rCap'}[s]));
  }
  d.querySelector('footer details').open = true;
  for (const s of ['start', 'backup', 'install', 'play', 'back']) {
    go(d, s); await sleep(30);
    const e = d.documentElement;
    step('no sideways scroll on ' + s, e.scrollWidth <= e.clientWidth && d.body.scrollWidth <= e.clientWidth, e.scrollWidth + ' > ' + e.clientWidth);
  }
}

async function run() {
  L = await (await fetch('layout.json')).json();
  FAKE = await (await fetch('fakefm1.js')).text();
  for (const s of [newUser, update, updateOld, sameBuild, colors, leftovers, resume, tagged, errors, confirms, nextSteps, playSteps, anotherPage, phone]) {
    if (L.only.length && !L.only.includes(s.name)) continue;
    try { await s(); } catch (e) { step('threw', false, e && e.stack || e); }
  }
  const {w} = await open('install');
  out.advice = w.eval('ADVICE.map(a => a[0])');
  out.phases = w.eval('Object.keys(PHASES)');
  await fetch('/result', {method: 'POST', body: JSON.stringify(out)});
}
run().catch(e => fetch('/result', {method: 'POST', body: JSON.stringify({fatal: String(e && e.stack || e)})}));
</script>"""


def main(argv):
    if len(argv) < 3:
        sys.exit(__doc__)
    fixture, pages, only = os.path.abspath(argv[1]), os.path.abspath(argv[2]), argv[3:]     # only: scenario functions, to run a few
    facts = json.load(open(os.path.join(fixture, "facts.json")))
    page = os.path.join(pages, PAGE)
    if not os.path.isfile(page):
        sys.exit("no built page at %s; run page/build.py --firmware with the fixture" % page)
    if not os.path.isfile(CHROME):
        sys.exit("no Google Chrome at %s" % CHROME)
    html = open(page, encoding="utf-8").read()
    static = []
    if facts["build_id"] not in html:
        static.append("the built page doesn't carry the fixture's firmware (build %s); build it with the fixture" % facts["build_id"][:16])
    if "const FM1_SIMULATOR" in html or "AGFzbQ" in html:
        static.append("the built page carries M-VAVE's simulator WebAssembly")
    # The release the page must name: RENDER_RELEASE then RENDER_BETA, read here on its own, not through build.py.
    screen = open(os.path.join(ROOT, "app", "screen.c"), encoding="utf-8").read()
    release = "".join(re.search(r'(?m)^#define %s "([^"]*)"$' % name, screen).group(1) for name in ("RENDER_RELEASE", "RENDER_BETA"))
    images = {facts["flash_sha256"]: {"identity": facts["product"], "kind": "open", "build": facts["build_id"]},
              facts["stock_flash_sha256"]: {"identity": "FM-1_015", "kind": "stock"}}
    site = tempfile.mkdtemp(prefix="fm1render.")
    result, done = {}, threading.Event()
    try:
        shutil.copy(page, os.path.join(site, PAGE))
        shutil.copy(os.path.join(HERE, "fakefm1.js"), os.path.join(site, "fakefm1.js"))
        with open(os.path.join(site, "index.html"), "w") as fh:
            fh.write(HARNESS)
        with open(os.path.join(site, "layout.json"), "w") as fh:
            json.dump({"facts": facts, "images": images, "only": only, "release": release}, fh)

        class Handler(http.server.SimpleHTTPRequestHandler):
            def __init__(self, *a, **kw):
                super().__init__(*a, directory=site, **kw)

            def log_message(self, *a):
                pass

            def do_POST(self):
                body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
                result.update(json.loads(body))
                self.send_response(204)
                self.end_headers()
                done.set()

        server = socketserver.ThreadingTCPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        profile = tempfile.mkdtemp(prefix="fm1chrome.")
        chrome = subprocess.Popen([CHROME, "--headless=new", "--disable-gpu", "--no-first-run", "--no-default-browser-check",
                                   "--user-data-dir=" + profile, "--window-size=1300,1000",
                                   "http://127.0.0.1:%d/index.html" % server.server_address[1]],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            finished = done.wait(900)
        finally:
            chrome.terminate()
            chrome.wait(10)
            server.shutdown()
            shutil.rmtree(profile, ignore_errors=True)
        if not finished:
            sys.exit("the installer test timed out after 15 minutes")
    finally:
        shutil.rmtree(site, ignore_errors=True)
    if "fatal" in result:
        sys.exit("the test page failed: " + result["fatal"])

    # Every message M-VAVE's code can raise on this page's paths has an entry.
    keys, phases = result["advice"], set(result["phases"])
    found = literals()
    covered = lambda m: m in phases or any(m == k or (re.search(r"[：: ]$", k) and m.startswith(k)) for k in keys)
    missing = sorted(m for m in found - OUT_OF_SCOPE if not covered(m))
    stale = sorted(OUT_OF_SCOPE - found)
    problems = static + ["%s: %s failed%s" % (s["scenario"], s["name"], " (%s)" % s["detail"] if s["detail"] else "") for s in result["steps"] if not s["ok"]]
    problems += ["no advice for M-VAVE's message %r" % m for m in missing] + ["OUT_OF_SCOPE names %r, which isn't in M-VAVE's code" % m for m in stale]
    by = {}
    for s in result["steps"]:
        by.setdefault(s["scenario"], [0, 0])
        by[s["scenario"]][0] += s["ok"]
        by[s["scenario"]][1] += 1
    print("installer, against a fake FM-1: " + ", ".join("%s %d of %d" % (k, v[0], v[1]) for k, v in by.items()) +
          "; M-VAVE's messages: %d of %d reachable here have advice, %d out of reach" % (len(found - OUT_OF_SCOPE) - len(missing), len(found - OUT_OF_SCOPE), len(OUT_OF_SCOPE)))
    if problems:
        print("\n%d PROBLEM%s:" % (len(problems), "" if len(problems) == 1 else "S"))
        for p in problems[:60]:
            print("  " + p)
        sys.exit(1)
    print("PASS: Wren x FM-1's page installs over stock and over another build, finishes an interrupted write, goes back to V15, "
          "backs up byte for byte, and says what to do on every error.")


if __name__ == "__main__":
    main(sys.argv)
