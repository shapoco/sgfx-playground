#!/usr/bin/env node
/*
 * Put demo3d into a flash dump of the Paradise: the launcher, the 64 KB
 * image and the part that runs from the flash window. The result is a new
 * 16 MB ROM for Paramix Studio to write ("Write new ROM to the device", "Only
 * write changes"). The stock firmware stays; only the four handlers of the
 * home screen are pointed at the launcher, which starts the program when A
 * and C are held and otherwise calls the originals.
 *
 *   node mkrom.js --rom backup.bin --pram pram.bin --xip xip.bin --out new.bin [--xip-off 0xC80000]
 *   node mkrom.js --rom new.bin --remove --out restored.bin     # the stock handlers back, our areas erased
 *
 * Where things go: the launcher and the image as the Devour Sphere port and
 * Paramix Studio place them (launcher at 0x0B0000 and image at 0x0A0000 when
 * that area is free: Land, Water, Sky; otherwise the launcher in the first
 * free 4 KB page after the firmware's code and the image right behind it:
 * Glacier, Tropical). The flash part is too big for what is left of the
 * firmware's own 1 MB window, so it goes to the highest erased run of the
 * area the firmware leaves unused (below the ID page at 0xD29000), and the
 * program moves the window there when it starts. It is linked for the start
 * of the window, so it runs from wherever it is put: this script writes the
 * place into the image's settings block ("TBPH" at 0x1D8). --xip-off names
 * another place (a multiple of 4 KB, erased).
 *
 * Taken over from the TexBreakout port's tools/mkrom.js, whose marks (TBPH,
 * TBXP) it keeps: either program replaces the other in a ROM. The launcher
 * template (../hw/stub_tpl.bin), the scene table search and the hook install
 * follow Paramix Studio (mameise, GPL-3.0-or-later): src/emu.js sceneTable(),
 * installStub(), installedOrigs(); src/feld.js freeStubOff().
 * GPL-3.0-or-later (this directory, see ../hw/NOTICE.md).
 */
'use strict';
const fs = require('fs');
const path = require('path');

const XIP_DEC = 0x11000;                      // the window shows the flash from here
const xip = (off) => 0x10000000 + off - XIP_DEC;
const APP_OFF_STD = 0xA0000, STUB_OFF_STD = 0xB0000;
const CODE_END = 0x10F000;                    // the Studio's six-field page; nothing of ours above
const PMXC = 0x43584D50, TBPH = 0x48504254, DSPH = 0x48505344, TBXP = 0x50584254;
const XIP_LO = 0x111000, XIP_HI = 0xD29000;  // the flash part: after the DPD firmware, below the ID page
const XIP_MAX = 0xE0000;                     // what link.ld gives it of the 1 MB window
const PH_APP = 0x1234ABCD, PH_AUTO = 0x66666661, PH_ORIG = [0x22222221, 0x33333331, 0x44444441, 0x55555551];
const HOOK_OFF = [0x40, 0x46, 0x4C, 0x52];    // the four hooks in the launcher, the originals at 0x94
const ORIG_OFF = 0x94;

const u32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
const w32 = (b, o, v) => { b[o] = v & 255; b[o + 1] = (v >>> 8) & 255; b[o + 2] = (v >>> 16) & 255; b[o + 3] = (v >>> 24) & 255; };
const hex = (v) => '0x' + v.toString(16).toUpperCase().padStart(6, '0');
function isFF(b, off, len) { for (let i = off; i < off + len; i++) if (b[i] !== 0xFF) return false; return true; }

function args() {
  const a = { remove: false, xipOff: null };
  const v = process.argv.slice(2);
  for (let i = 0; i < v.length; i++) {
    const k = v[i];
    if (k === '--rom') a.rom = v[++i]; else if (k === '--pram') a.pram = v[++i]; else if (k === '--xip') a.xip = v[++i];
    else if (k === '--out') a.out = v[++i]; else if (k === '--stub') a.stub = v[++i];
    else if (k === '--remove') a.remove = true;
    else if (k === '--xip-off') a.xipOff = Number(v[++i]);
    else throw new Error('unknown argument ' + k);
  }
  if (!a.rom || !a.out || (!a.remove && (!a.pram || !a.xip))) {
    console.error('usage: node mkrom.js --rom backup.bin --pram pram.bin --xip xip.bin --out new.bin [--xip-off 0x...]\n' +
                  '       node mkrom.js --rom new.bin --remove --out restored.bin');
    process.exit(2);
  }
  a.stub = a.stub || path.join(__dirname, '..', 'hw', 'stub_tpl.bin');
  return a;
}

/** The firmware's scene table: name -> offset of the entry (28 bytes: name pointer, ?, ?, four handlers) */
function sceneTable(d) {
  const names = new Map();
  for (let i = 0; i + 5 < d.length; i++) {
    if (d[i] !== 0x50 || d[i + 1] !== 0x53 || d[i + 2] !== 0x49 || d[i + 3] !== 0x44 || d[i + 4] !== 0x5F) continue;   // "PSID_"
    let j = i + 5;
    while (j < d.length && ((d[j] >= 0x41 && d[j] <= 0x5A) || (d[j] >= 0x30 && d[j] <= 0x39) || d[j] === 0x5F)) j++;
    if (d[j] !== 0) continue;
    names.set(xip(i), Buffer.from(d.buffer, d.byteOffset + i, j - i).toString('latin1'));
    i = j;
  }
  const ptrs = [];
  for (let o = 0; o + 4 <= d.length; o += 4) { const w = u32(d, o); if (names.has(w)) ptrs.push([o, w]); }
  if (!ptrs.length) throw new Error('scene table not found (is this a Paradise dump?)');
  let best = [], run = [ptrs[0]];
  for (let k = 1; k < ptrs.length; k++) {
    if (ptrs[k][0] - ptrs[k - 1][0] === 28) run.push(ptrs[k]);
    else { if (run.length > best.length) best = run; run = [ptrs[k]]; }
  }
  if (run.length > best.length) best = run;
  const base = best[0][0] - 4, tab = {};
  best.forEach(([o, w], i) => { tab[names.get(w)] = base + i * 28; });
  return tab;
}

/** Where the launcher goes: the Studio's place when free, else the first free page after the code */
function stubPlace(rom) {
  if (isFF(rom, STUB_OFF_STD, 0x2000) && isFF(rom, APP_OFF_STD, 0x10000)) return { stub: STUB_OFF_STD, app: APP_OFF_STD };
  let p = CODE_END;
  while (p > 0x90000 && isFF(rom, p - 0x1000, 0x1000)) p -= 0x1000;
  return { stub: p, app: p + 0x1000 };
}

const sectors = (n) => (n + 0xFFF) & ~0xFFF;

/** Where the flash part goes: the highest run of erased sectors in the unused area that holds it */
function xipPlace(rom, len) {
  const need = sectors(len);
  let end = XIP_HI;
  while (end - need >= XIP_LO) {
    let p = end;
    while (p > end - need && isFF(rom, p - 0x1000, 0x1000)) p -= 0x1000;
    if (p === end - need) return p;
    end = p - 0x1000;   // the sector at p - 0x1000 is in use: try below it
  }
  return -1;
}

/** The flash part an installed image names: { off, len } or null (the Devour Sphere port's block counts too) */
function xipOf(rom, app) {
  const m = u32(rom, app + 0x1D8);
  if (m !== TBPH && m !== DSPH) return null;
  const off = u32(rom, app + 0x1E0), len = u32(rom, app + 0x1E4);
  return len && off + len <= rom.length ? { off, len } : null;
}

/** Our launcher already installed? Returns { stub, app, origs } or null */
function installed(rom, tab) {
  const home = tab.PSID_HOME;
  const cur = [0, 1, 2, 3].map((k) => u32(rom, home + 12 + 4 * k));
  for (const stub of [STUB_OFF_STD, ...Array.from({ length: (CODE_END - 0x90000) / 0x1000 }, (_, i) => 0x90000 + i * 0x1000)]) {
    const lo = xip(stub), hi = lo + 0x1000;
    if (!cur.every((v) => v >= lo && v < hi)) continue;
    const origs = PH_ORIG.map((_, k) => u32(rom, stub + ORIG_OFF + 4 * k));
    const app = (u32(rom, stub + 0x08) - 0x10000000 + XIP_DEC) >>> 0;   // the stub's APP_SRC literal (ldr r4, =APP_SRC)
    return { stub, app, origs };
  }
  return null;
}

function main() {
  const a = args();
  const rom = new Uint8Array(fs.readFileSync(a.rom));
  if (rom.length !== 0x1000000) throw new Error('the Paradise image must be 16 MB (got ' + rom.length + ')');
  if (Buffer.from(rom.subarray(0, 8)).toString('latin1') !== 'SONIXDEV') throw new Error('not a Paradise flash dump (SONIXDEV header missing)');
  const tab = sceneTable(rom);
  if (!tab.PSID_HOME) throw new Error('home screen not found in the scene table');
  const prev = installed(rom, tab);
  const out = new Uint8Array(rom);

  if (a.remove) {
    if (!prev) throw new Error('no launcher of ours is installed');
    PH_ORIG.forEach((_, k) => w32(out, tab.PSID_HOME + 12 + 4 * k, prev.origs[k]));
    const px = xipOf(rom, prev.app);
    out.fill(0xFF, prev.stub, prev.stub + 0x1000); out.fill(0xFF, prev.app, prev.app + 0x10000);
    if (px) out.fill(0xFF, px.off, px.off + sectors(px.len));
    fs.writeFileSync(a.out, out);
    console.log('removed: handlers restored, launcher ' + hex(prev.stub) + ' and image ' + hex(prev.app) +
                (px ? ' and flash part ' + hex(px.off) + ' (' + px.len + ' B)' : '') + ' erased -> ' + a.out);
    return;
  }

  const pram = new Uint8Array(fs.readFileSync(a.pram));
  if (pram.length > 0x10000) throw new Error('the PRAM image is over 64 KB');
  if (u32(pram, 0x140) !== PMXC) throw new Error('the image has no PMXC block at 0x140');
  if (u32(pram, 0x1D8) !== TBPH) throw new Error('the image has no TBPH block at 0x1D8 (not an image of this program)');
  const xipLen = u32(pram, 0x1E4);
  const xipBin = new Uint8Array(fs.readFileSync(a.xip));
  if (xipBin.length !== xipLen) throw new Error('xip.bin is ' + xipBin.length + ' bytes, the image expects ' + xipLen);
  if (u32(xipBin, 0) !== TBXP) throw new Error('xip.bin does not start with the TBXP mark');
  if (xipLen > XIP_MAX) throw new Error('the flash part is over ' + XIP_MAX + ' bytes (the window, see link.ld)');

  // the places: a previous install of ours counts as free
  const place = prev || stubPlace(rom);
  const stub = place.stub, app = place.app;
  const clean = new Uint8Array(rom);
  if (prev) {
    clean.fill(0xFF, prev.stub, prev.stub + 0x1000); clean.fill(0xFF, prev.app, prev.app + 0x10000);
    const px = xipOf(rom, prev.app);
    if (px) clean.fill(0xFF, px.off, px.off + sectors(px.len));
  }
  const xipOff = a.xipOff !== null ? a.xipOff : xipPlace(clean, xipLen);
  if (xipOff < 0) throw new Error('no erased run of ' + sectors(xipLen) + ' bytes between ' + hex(XIP_LO) + ' and ' + hex(XIP_HI) + ' for the flash part');
  if (!Number.isInteger(xipOff) || (xipOff & 0xFFF)) throw new Error('--xip-off must be a multiple of 4 KB');
  const need = [[stub, 0x1000, 'launcher', CODE_END], [app, 0x10000, 'image', CODE_END], [xipOff, sectors(xipLen), 'flash part', XIP_HI]];
  for (const [o, n, what, lim] of need) {
    if (o + n > lim) throw new Error(what + ' at ' + hex(o) + ' reaches past ' + hex(lim));
    if (!isFF(clean, o, n)) throw new Error(what + ' at ' + hex(o) + ' (' + n + ' bytes): the area is in use');
  }
  if (xipOff < XIP_LO) throw new Error('flash part at ' + hex(xipOff) + ': below ' + hex(XIP_LO));
  for (const [o, n] of need) for (const [p, m] of need) if (o !== p && o < p + m && p < o + n) throw new Error('areas overlap');
  w32(pram, 0x1E0, xipOff);   // where the program moves its window to

  // the launcher: the template with its placeholders filled in
  const st = new Uint8Array(fs.readFileSync(a.stub));
  const origs = prev ? prev.origs : [0, 1, 2, 3].map((k) => u32(rom, tab.PSID_HOME + 12 + 4 * k));
  const put = (ph, v) => { let n = 0; for (let i = 0; i + 4 <= st.length; i += 2) if (u32(st, i) === ph) { w32(st, i, v); n++; } if (n !== 1) throw new Error('launcher template does not fit (placeholder ' + hex(ph) + ' found ' + n + ' times)'); };
  put(PH_APP, xip(app));
  PH_ORIG.forEach((ph, k) => put(ph, origs[k]));
  for (let i = 0; i + 4 <= st.length; i += 2) if (u32(st, i) === PH_AUTO) w32(st, i, 0);
  out.set(clean);   // a previous install of ours is gone
  out.fill(0xFF, stub, stub + 0x1000); out.set(st, stub);
  out.fill(0x00, app, app + 0x10000); out.set(pram, app);
  out.fill(0xFF, xipOff, xipOff + sectors(xipLen)); out.set(xipBin, xipOff);
  HOOK_OFF.forEach((h, k) => w32(out, tab.PSID_HOME + 12 + 4 * k, (xip(stub) + h) | 1));

  fs.writeFileSync(a.out, out);
  let changed = 0; for (let i = 0; i < out.length; i += 0x1000) { for (let j = i; j < i + 0x1000; j++) if (out[j] !== rom[j]) { changed++; break; } }
  console.log('home screen handlers: ' + origs.map((v) => '0x' + v.toString(16)).join(' ') + ' -> launcher at ' + hex(stub));
  console.log('image ' + hex(app) + ' (' + pram.length + ' B), flash part ' + hex(xipOff) + ' (' + xipLen + ' B)');
  console.log(changed + ' sectors of 4 KB differ from the input -> ' + a.out);
}

try { main(); } catch (e) { console.error('mkrom.js: ' + e.message); process.exit(1); }
