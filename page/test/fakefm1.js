/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * A fake FM-1 at the SysEx level, for page/test/generate.py. It stands behind navigator.requestMIDIAccess
 * and answers what the page sends through M-VAVE's own code: the updater's 00 59 frames (identity 17,
 * capability 49, arming 50, the block requests 48 it drives itself, the factory voices 33 and 34) and the
 * project library's F0 7D 'FM' 02 frames (0, 21, 22, 11, 23, 15, 1, 2 and 6, the reads). Its framing is written
 * here from the protocol, not borrowed from sdk/WebUpdate.js, so a fault in either shows.
 *
 * It plays one unit: stock V15, a build with M-VAVE's Open updater (Open itself, Frank or Wren), or the
 * vendor updater (update mode).
 * A write is two phases, as M-VAVE's updater runs it: in the application the FM-1 asks for the package's
 * header, directory and updater, then restarts into update mode; there it asks for the header, directory
 * and flash image, then restarts on what it was given. Every block it is sent is kept, and the flash image
 * it ends up with is named by its SHA-256 from opts.images, so a byte the page sends wrong makes it come
 * back as firmware nobody knows. Faults are switched on by opts.faults.
 *
 * Its ports are named FM-1, or with opts.loaderName (USB Composite Device) in update mode, as a Mac shows them.
 * fake.plugs keeps when each pair appeared and as what.
 *
 * Evaluated in the page's own window (its EventTarget, Event and Uint8Array), as `(source)(opts)`. */
(function FakeFM1(opts) {
  'use strict';
  const faults = Object.assign({}, opts.faults || {});
  const fake = {log: [], problems: [], written: [], loaders: [], plugs: [], requests: 0, midiRequests: 0, served: 0};
  const dev = {
    mode: opts.mode || 'app',
    fw: Object.assign({}, opts.firmware),               // {identity, kind: 'stock' | 'open' | 'unknown', build}
    capState: opts.capState || 0,
    bank: opts.bank ? Uint8Array.from(opts.bank) : null,
    first: opts.first || (opts.bank ? opts.bank.length : 0),
    kits: opts.kits || 1,
    multi: !!opts.multi,
    project: opts.project ? Uint8Array.from(opts.project) : null,
    factory: new Uint8Array(16384), factoryWrites: 0, armed: null,
  };
  fake.dev = dev; fake.faults = faults;
  const LOADER = 'ota-FM-1_015';
  const le = (n, width) => Array.from({length: width}, (_, i) => (n >>> (8 * i)) & 255);
  const rd = (p, at, n) => { let v = 0; for (let i = 0; i < n; i++) v += p[at + i] * 2 ** (8 * i); return v; };

  /* 7-bit packing: 8-bit bytes as an LSB-first bit stream in 7-bit MIDI data bytes. */
  function pack7(bytes) {
    const out = []; let bits = 0, value = 0;
    for (const b of bytes) { value |= b << bits; bits += 8; while (bits >= 7) { out.push(value & 127); value >>>= 7; bits -= 7; } }
    if (bits) out.push(value & 127);
    return out;
  }
  function unpack7(seven) {
    const out = []; let bits = 0, value = 0;
    for (const b of seven) { value |= b << bits; bits += 7; if (bits >= 8) { out.push(value & 255); value >>>= 8; bits -= 8; } }
    return {out, ok: bits < 7 && value === 0};
  }
  /* The updater's frames: F0, packed [00 59 cmd len-lo len-hi 0 payload... ~sum], F7. */
  function frame(command, payload) {
    let sum = 0; for (const b of payload) sum = (sum + b) & 255;
    return [240, ...pack7([0, 89, command, payload.length & 255, payload.length >> 8, 0, ...payload, (~sum) & 255]), 247];
  }
  function parseFrame(bytes) {
    if (bytes.slice(1, -1).some(b => b > 127)) return null;
    const {out: raw, ok} = unpack7(bytes.slice(1, -1));
    if (!ok || raw.length < 7 || raw[0] !== 0 || raw[1] !== 89 || rd(raw, 3, 3) !== raw.length - 7) return null;
    let sum = 0; for (let i = 6; i < raw.length; i++) sum = (sum + raw[i]) & 255;
    return sum === 255 ? {command: raw[2], data: raw.slice(6, -1)} : null;
  }
  /* The project library's frames: F0 7D 'F' 'M' 02 cmd token-lo token-hi packed checksum F7, the sum
     from 7D through the checksum zero modulo 128; replies set bit 6 of cmd and lead with a status. */
  function parseDemo(bytes) {
    if (bytes.length < 10 || bytes[1] !== 125 || bytes[2] !== 70 || bytes[3] !== 77 || bytes[4] !== 2) return null;
    let s = 0; for (let i = 1; i < bytes.length - 1; i++) { if (bytes[i] > 127) return null; s += bytes[i]; }
    if (s % 128) return null;
    const {out, ok} = unpack7(bytes.slice(8, -2));
    return ok ? {command: bytes[5], token: bytes[6] | bytes[7] << 7, data: out} : null;
  }
  function demoReply(command, token, payload) {
    const data = [240, 125, 70, 77, 2, command | 64, token & 127, token >> 7, ...pack7(payload)];
    let s = 0; for (let i = 1; i < data.length; i++) s += data[i];
    data.push((128 - s % 128) % 128, 247);
    return data;
  }

  /* The ports. A restart takes the old pair away and brings a new one. */
  let serial = 0, ports = null;
  class Port extends EventTarget {
    constructor(type, name) { super(); this.type = type; this.id = type + '-' + (++serial); this.name = name || 'FM-1'; this.manufacturer = name ? 'Other' : 'M-VAVE'; this.state = 'connected'; this.connection = 'closed'; }
    open() { if (this.state !== 'connected') return Promise.reject(new DOMException('The port is gone.', 'InvalidStateError')); this.connection = 'open'; return Promise.resolve(this); }
    close() { this.connection = 'closed'; return Promise.resolve(this); }
  }
  class Output extends Port {
    constructor(name) { super('output', name); }
    send(data) {
      if (this.state !== 'connected') throw new DOMException('The port is disconnected.', 'InvalidStateError');
      const bytes = Array.from(data), pair = ports;
      queueMicrotask(() => { if (pair && pair === ports) receive(bytes); });
    }
  }
  /* Another MIDI device on the computer, which never answers: a forced connect probes it too. */
  class Silent extends Port { constructor(name) { super('output', name); } send() { if (this.state !== 'connected') throw new DOMException('The port is disconnected.', 'InvalidStateError'); fake.log.push('to ' + this.name); } }
  const access = new EventTarget();
  access.inputs = new Map(); access.outputs = new Map(); access.sysexEnabled = true;
  fake.access = access;
  for (const name of opts.others || []) {
    const input = new Port('input', name), output = new Silent(name);
    access.inputs.set(input.id, input); access.outputs.set(output.id, output);
  }
  function plug() {
    const name = dev.mode === 'loader' && opts.loaderName ? opts.loaderName : 'FM-1';
    fake.plugs.push({at: Date.now(), mode: dev.mode, name});
    const input = new Port('input', name === 'FM-1' ? null : name), output = new Output(name === 'FM-1' ? null : name);
    ports = {input, output};
    access.inputs.set(input.id, input); access.outputs.set(output.id, output);
    access.dispatchEvent(new Event('statechange'));
  }
  function unplug() {
    if (!ports) return;
    for (const p of [ports.input, ports.output]) { p.state = 'disconnected'; p.connection = 'closed'; }
    access.inputs.delete(ports.input.id); access.outputs.delete(ports.output.id);
    ports = null;
    access.dispatchEvent(new Event('statechange'));
  }
  function send(bytes) {
    const pair = ports;
    if (!pair) return;
    queueMicrotask(() => {
      if (pair !== ports || pair.input.connection !== 'open') return;
      const ev = new Event('midimessage');
      Object.defineProperty(ev, 'data', {value: Uint8Array.from(bytes)});
      pair.input.dispatchEvent(ev);
    });
  }
  function restart(mode, ms) {
    setTimeout(unplug, 30);
    setTimeout(() => { dev.mode = mode; if (!faults.stayGone) plug(); else fake.log.push('gone'); }, ms || 300);
  }
  fake.plugIn = () => { faults.stayGone = false; if (!ports) plug(); };
  fake.unplug = unplug;

  /* In update mode M-VAVE's updater answers ota-FM-1_015, or with opts.taggedLoader, as the unit did on
   * 2026-10-27, ota-FM1C_ and the first 16 hex digits of the build it was armed with. */
  function identity() {
    if (dev.mode !== 'loader') return dev.fw.identity;
    return opts.taggedLoader && dev.armed ? 'ota-FM1C_' + dev.armed.tag.slice(0, 16) : LOADER;
  }
  function receive(bytes) {
    if (bytes.length === 6 && [240, 34, 36, 53, 127, 247].every((b, i) => bytes[i] === b)) return startServe();
    if (bytes[1] === 125) return library(bytes);
    const f = parseFrame(bytes);
    if (!f) { fake.problems.push('a frame the FM-1 could not read'); return; }
    fake.log.push('u' + f.command);
    if (f.command === 17) {
      if (faults.noIdentity) return;
      const id = Array.from(identity(), c => c.charCodeAt(0));
      return send(frame(17, [...id, ...new Array(27 - id.length).fill(0)]));
    }
    if (f.command === 48) return served(f.data);
    if (dev.mode !== 'app') return;
    if (f.command === 49 && dev.fw.kind === 'open') {
      const cap = [70, 77, 67, 49, 1, 7, dev.capState, 1, ...le(512, 2), ...le(1048576, 4)];
      for (let i = 0; i < 32; i++) cap.push(parseInt(dev.fw.build.slice(i * 2, i * 2 + 2), 16));
      return send(frame(49, [...cap, 0]));
    }
    if (f.command === 50 && dev.fw.kind === 'open') {
      const d = f.data, tag = Array.from(d.slice(6, 38), b => b.toString(16).padStart(2, '0')).join('');
      if (d.length !== 38 || d[0] !== 1 || d[1] !== 7) fake.problems.push('an arming request the FM-1 could not read');
      dev.armed = {size: rd(d, 2, 4), tag};
      fake.log.push('arm ' + tag.slice(0, 16) + ' ' + dev.armed.size);
      return send(frame(50, [faults.refuseArm ? 1 : 0]));
    }
    if ((f.command === 33 || f.command === 34) && dev.fw.kind === 'stock') {
      const d = f.data;
      if (f.command === 34) {
        const at = d[1] | d[2] << 8;
        if (d.length !== 520 || d[0] !== 5 || d[6] !== 2) fake.problems.push('a voice block the FM-1 could not read');
        else if (!faults.refuseVoices) { dev.factory.set(d.slice(8), at); dev.factoryWrites++; }
      }
      return send(frame(0, [faults.refuseVoices ? 1 : 0]));
    }
  }

  /* A write, driven by the FM-1: it asks for each block and waits for it. */
  let serve = null;
  function startServe() {
    if (dev.mode === 'app' && dev.fw.kind === 'open' && !dev.armed) { fake.log.push('not armed'); return; }
    if (dev.mode === 'app' && dev.fw.kind === 'unknown') return;
    const phase = dev.mode === 'app' ? 1 : 2;
    fake.log.push('phase' + phase);
    serve = {phase, store: new Map(), queue: [], pending: null, seq: 0, blocks: 0, entries: null};
    ask(0, 64);
  }
  function ask(addr, len, finish) {
    serve.seq = (serve.seq + 1) & 255;
    serve.pending = {addr, len, finish, seq: serve.seq};
    fake.requests++;
    send(frame(48, [serve.seq, ...le(addr, 4), ...le(len, 3)]));
  }
  function decode(bytes) {
    const p = Uint8Array.from(bytes); let k = 0xffff;
    for (let i = 0; i < p.length; i++) { p[i] ^= k & 255; k = ((k << 1) ^ (k & 0x8000 ? 0x1021 : 0)) & 0xffff; }
    return p;
  }
  function bytesAt(store, addr, len) {
    const out = new Uint8Array(len);
    for (let at = addr; at < addr + len;) {
      const block = store.get(at);
      if (!block) return null;
      out.set(block.slice(0, addr + len - at), at - addr); at += block.length;
    }
    return out;
  }
  function served(data) {
    const p = serve && serve.pending;
    if (!p) { fake.problems.push('a block nobody asked for'); return; }
    const echo = [p.seq, ...le(p.addr, 4), ...le(p.len, 3)];
    if (!echo.every((b, i) => data[i] === b)) { fake.problems.push('a block that does not answer its request'); return; }
    const body = data.slice(8);
    serve.pending = null;
    if (p.finish) {
      if (String.fromCharCode(...body) !== 'success\0') fake.problems.push('a finish that does not say success');
      return finishPhase();
    }
    if (body.length !== p.len) fake.problems.push('a block of ' + body.length + ' bytes for ' + p.len);
    serve.store.set(p.addr, Uint8Array.from(body));
    fake.served += body.length;
    if (p.addr === 0) {
      // The header names how many directory entries follow, 80 bytes each, asked for 512 bytes at most.
      const head = decode(body), end = 64 + rd(head, 8, 2) * 80;
      serve.count = rd(head, 8, 2); serve.stage = 'directory';
      for (let at = 64; at < end; at += 512) serve.queue.push([at, Math.min(512, end - at)]);
    } else if (serve.stage === 'directory') {
      if (!serve.queue.length) {
        const table = bytesAt(serve.store, 64, serve.count * 80), entries = [];
        for (let i = 0; i < serve.count; i++) {
          const e = decode(table.slice(i * 80, i * 80 + 80));
          entries.push({type: rd(e, 0, 2), offset: rd(e, 8, 4), size: rd(e, 12, 4)});
        }
        const want = entries.find(e => e.type === (serve.phase === 1 ? 100 : 0));
        if (!want) { fake.problems.push('a package without the ' + (serve.phase === 1 ? 'updater' : 'flash image')); return; }
        serve.want = want; serve.stage = 'data';
        for (let at = want.offset; at < want.offset + want.size; at += 512) serve.queue.push([at, Math.min(512, want.offset + want.size - at)]);
      }
    } else {
      serve.blocks++;
      if (faults.stallAfter && serve.phase === (faults.stallPhase || 1) && serve.blocks === faults.stallAfter) {
        fake.log.push('stalled in phase ' + serve.phase);      // stops asking, and stays where it is
        faults.stallAfter = 0;
        return;
      }
      if (serve.phase === 2 && faults.unplugAfter && serve.blocks === faults.unplugAfter) {
        fake.log.push('unplugged mid-write');
        faults.unplugAfter = 0; faults.stayGone = true;
        serve = null; unplug();
        setTimeout(() => { dev.mode = 'loader'; }, 0);
        return;
      }
    }
    const next = serve.queue.shift();
    if (next) return ask(next[0], next[1]);
    ask(serve.phase === 1 ? 0xe0000000 : 0xf0000000, 8, true);
  }
  async function finishPhase() {
    const s = serve; serve = null;
    const bytes = bytesAt(s.store, s.want.offset, s.want.size);
    const hash = bytes ? Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', bytes)), b => b.toString(16).padStart(2, '0')).join('') : 'missing';
    if (s.phase === 1) {
      fake.loaders.push(hash);
      fake.log.push('loader ' + hash.slice(0, 16));
      if (faults.stayGoneAfterPhase1) faults.stayGone = true;
      return restart('loader');
    }
    fake.written.push(hash);
    const known = (opts.images || {})[hash];
    fake.log.push('flash ' + hash.slice(0, 16) + ' ' + (known ? known.identity : 'unknown'));
    const was = dev.fw.kind;
    dev.fw = known ? Object.assign({}, known) : {identity: 'GARBLED', kind: 'unknown'};
    if (faults.wrongBuild && dev.fw.kind === 'open') dev.fw.build = '0'.repeat(64);
    if (dev.armed && dev.fw.kind === 'open' && dev.armed.tag !== dev.fw.build) fake.problems.push('armed with ' + dev.armed.tag.slice(0, 16) + ', wrote ' + String(dev.fw.build).slice(0, 16));
    if (dev.fw.kind === 'open' && was !== 'open') { dev.bank = null; dev.first = 0; }     // stock's leftovers: no readable bank
    dev.armed = null;
    restart('app');
  }

  /* The project library: the Open updater's builds only (Open, Frank, Wren), in the application. It
     answers the reads; anything else, a bank write among them, is logged and turned down. */
  function library(bytes) {
    const f = parseDemo(bytes);
    if (!f) { fake.problems.push('a library frame the FM-1 could not read'); return; }
    if (dev.mode !== 'app' || dev.fw.kind !== 'open') return;
    fake.log.push('l' + f.command);
    const d = f.data, ok = payload => send(demoReply(f.command, f.token, [0, ...payload])), no = code => send(demoReply(f.command, f.token, [code]));
    const state = dev.bank ? 2 : 0, total = dev.bank ? dev.bank.length : 0;
    switch (f.command) {
      case 0: return ok([4, 16, 0, 4064 & 255, 4064 >> 8, 0, 5, 5, 5, 5, 0, 0, 0, 2]);
      case 21: return ok([1, 4264 & 255, 4264 >> 8, ...le(462848, 4)]);
      case 22: return ok([1, 128, 4, 0, ...le(446464, 4), 3]);
      case 11: return ok([state, ...le(state === 2 ? dev.first : 0, 4), ...le(466944, 4)]);
      case 23: return dev.multi ? ok([state, ...le(total, 4), state === 2 ? dev.kits : 0, 0, 16]) : no(71);
      /* The screen's color set: asked with no byte, chosen with one, and busy as often as faults.colorBusy says. */
      case 24: {
        if (faults.noColors || d.length > 1 || d[0] >= 4) return no(71);
        if (faults.colorBusy) { faults.colorBusy--; return no(67); }
        if (d.length) { dev.color = d[0]; fake.log.push('color ' + d[0]); }
        return ok([dev.color || 0]);
      }
      case 15: {
        const at = rd(d, 0, 4), n = d[4];
        if (state !== 2 || d.length !== 5 || !n || n > 64 || at + n > total) return no(71);
        const part = Array.from(dev.bank.slice(at, at + n));
        if (faults.corruptRead && at <= faults.corruptRead && faults.corruptRead < at + n) part[faults.corruptRead - at] ^= 1;
        return ok(part);
      }
      case 1: {
        if (!dev.project) return no(71);
        dev.transfer = d[0] === 3 ? dev.project : dev.project.slice(0, 4064);
        return ok([dev.transfer.length & 255, dev.transfer.length >> 8]);
      }
      case 2: {
        const at = d[0] | d[1] << 8, n = d[2];
        if (!dev.transfer || at + n > dev.transfer.length) return no(71);
        return ok(Array.from(dev.transfer.slice(at, at + n)));
      }
      case 6: dev.transfer = null; return ok([]);
      default: return no(71);
    }
  }

  if (!opts.unplugged) plug();
  return fake;
})
