// Runs the web build of an application for a few frames without a browser
// and reports what it drew:  node check.js app.wasm [WxH] [seconds] [x=LINE ...] [out=FRAME.ppm]
'use strict';
const fs = require('fs');
(async () => {
  const [path, ...rest] = process.argv.slice(2);
  // What the application prints goes to the console; the rest of WASI is not needed
  let ex = null, text = '';
  const fdWrite = (fd, iov, n, written) => {
    const dv = new DataView(ex.memory.buffer);
    let total = 0;
    for (let i = 0; i < n; i++) {
      const ptr = dv.getUint32(iov + 8 * i, true), len = dv.getUint32(iov + 8 * i + 4, true);
      text += Buffer.from(ex.memory.buffer, ptr, len).toString('utf8');
      total += len;
    }
    dv.setUint32(written, total, true);
    for (let at; (at = text.indexOf('\n')) >= 0; text = text.slice(at + 1)) console.log('| ' + text.slice(0, at));
    return 0;
  };
  const clockTimeGet = (id, precision, out) => {
    new DataView(ex.memory.buffer).setBigUint64(out, process.hrtime.bigint(), true);
    return 0;
  };
  const wasi = new Proxy({ fd_write: fdWrite, clock_time_get: clockTimeGet }, {
    get: (t, n) => t[n] || (n === 'proc_exit' ? () => { throw new Error('exit'); } : () => 0),
  });
  const { instance } = await WebAssembly.instantiate(fs.readFileSync(path), { wasi_snapshot_preview1: wasi, env: { emscripten_notify_memory_growth: () => {} } });
  ex = instance.exports;
  if (ex._initialize) ex._initialize();
  let seconds = 2;
  const lines = [];
  let out = null;
  for (const a of rest) {
    const m = /^(\d+)x(\d+)$/.exec(a);
    if (m) {
      if (!ex.app_set_screen(+m[1], +m[2])) throw new Error(`screen ${a} refused`);
    } else if (a.startsWith('x=')) lines.push(a.slice(2));
    else if (a.startsWith('out=')) out = a.slice(4);
    else seconds = parseFloat(a);
  }
  ex.app_set_clock(Date.now() / 1000, -new Date().getTimezoneOffset());
  ex.app_init();
  for (const line of lines) {
    const mem = new Uint8Array(ex.memory.buffer, ex.app_command_buffer(), 256);
    const bytes = new TextEncoder().encode(line).subarray(0, 255);
    mem.set(bytes);
    mem[bytes.length] = 0;
    ex.app_command();
  }
  const W = ex.app_get_width(), H = ex.app_get_height();
  const t0 = process.hrtime.bigint();
  let frames = 0;
  for (let t = 0; t <= seconds + 1e-6; t += 1 / 30, frames++) ex.app_frame(t);
  const ms = Number(process.hrtime.bigint() - t0) / 1e6;
  const fb = new Uint16Array(ex.memory.buffer, ex.app_get_fb(), W * H);
  const colors = new Set(fb);
  let sum = 0;
  for (const p of fb) sum = (sum * 31 + p) >>> 0;
  console.log(`${path}: ${W}x${H}, ${frames} frames, ${(ms / frames).toFixed(2)} ms each, ` +
    `${colors.size} colors, checksum ${sum.toString(16)}, memory ${(ex.memory.buffer.byteLength / 1048576).toFixed(1)} MB`);
  if (out) {
    // The last frame as a binary PPM
    const rgb = Buffer.alloc(W * H * 3);
    for (let i = 0; i < W * H; i++) {
      const p = ((fb[i] & 0xff) << 8) | (fb[i] >> 8);  // RGB565_SWAPPED
      rgb[3 * i] = (p >> 11) << 3, rgb[3 * i + 1] = ((p >> 5) & 63) << 2, rgb[3 * i + 2] = (p & 31) << 3;
    }
    fs.writeFileSync(out, Buffer.concat([Buffer.from(`P6\n${W} ${H}\n255\n`), rgb]));
  }
  if (colors.size < 2) { console.error('nothing was drawn'); process.exit(1); }
})().catch((e) => { console.error(e.message); process.exit(1); });
