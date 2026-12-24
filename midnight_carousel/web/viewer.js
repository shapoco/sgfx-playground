// Viewer of an application built for the web (starter/common/web/main.cpp):
// loads the WebAssembly module and copies its RGB565_SWAPPED frame buffer to
// the <canvas id="screen"> every frame.
//
// startDemoViewer({ wasm: 'app.wasm', screenQuery: false, pointer: true, keys: true })
//
// Optional elements of the page: id="status" (errors), id="fps".
// The canvas fills the width of the page; an upright screen is narrowed so
// that it fits the height of the window.
//
// screenQuery: take the screen size from ?screen=WxH in the URL (the module
//   refuses sizes it was not built for).
// pointer: pass the mouse / touch (one pointer) in screen pixels; a mouse
//   moving with no button down hovers.
// keys: the arrow keys and Z X A S are the buttons up, down, left, right,
//   A, B, X, Y of the application.
// ?x=LINE in the URL (repeatable) goes to the application's command hook.
// prefix: of the module's exports (default 'app').

'use strict';

// RGB565 -> 8-bit expansion tables
const LUT5 = new Uint8Array(32);
const LUT6 = new Uint8Array(64);
for (let i = 0; i < 32; i++) LUT5[i] = Math.round(i * 255 / 31);
for (let i = 0; i < 64; i++) LUT6[i] = Math.round(i * 255 / 63);

async function startDemoViewer(opts) {
  const statusEl = document.getElementById('status');
  const fpsEl = document.getElementById('fps');
  
  try {
    // WASI: what the application prints (printf) goes to the console. fd_write
    // must report the bytes it took, or the C library's stdio goes astray;
    // nothing else of WASI is needed.
    let ex = null, printed = '';
    const fdWrite = (fd, iov, count, written) => {
      const view = new DataView(ex.memory.buffer);
      let total = 0;
      for (let i = 0; i < count; i++) {
        const ptr = view.getUint32(iov + 8 * i, true), len = view.getUint32(iov + 8 * i + 4, true);
        printed += new TextDecoder().decode(new Uint8Array(ex.memory.buffer, ptr, len));
        total += len;
      }
      view.setUint32(written, total, true);
      for (let at; (at = printed.indexOf('\n')) >= 0; printed = printed.slice(at + 1)) {
        console.log(printed.slice(0, at));
      }
      return 0;
    };
    // The clock (std::chrono), in nanoseconds
    const clockTimeGet = (id, precision, out) => {
      new DataView(ex.memory.buffer).setBigUint64(out, BigInt(Math.round(performance.now() * 1e6)), true);
      return 0;
    };
    const wasiStubs = new Proxy({ fd_write: fdWrite, clock_time_get: clockTimeGet }, {
      get: (target, name) => target[name] || (name === 'proc_exit' ? () => { throw new Error('exit'); } : () => 0),
    });
    const resp = await fetch(opts.wasm);
    if (!resp.ok) throw new Error(`fetch failed: ${resp.status}`);
    const { instance } = await WebAssembly.instantiate(await resp.arrayBuffer(), {
      wasi_snapshot_preview1: wasiStubs,
      env: { emscripten_notify_memory_growth: () => {} },
    });
    ex = instance.exports;
    const fn = (name) => ex[`${opts.prefix || 'app'}_${name}`];
    if (ex._initialize) ex._initialize();
    let sizeError = '';
    if (opts.screenQuery) {
      const wanted = parseScreenSize(new URLSearchParams(location.search));
      if (wanted && !fn('set_screen')(wanted.w, wanted.h)) {
        sizeError = `screen ${wanted.w}x${wanted.h} is not supported`;
      }
    }
    if (fn('set_clock')) {
      const now = new Date();
      fn('set_clock')(now.getTime() / 1000, -now.getTimezoneOffset());
    }
    fn('init')();
    // ?x=LINE: lines for the application's command hook
    if (fn('command')) {
      const buf = fn('command_buffer')();
      for (const line of new URLSearchParams(location.search).getAll('x')) {
        const bytes = new TextEncoder().encode(line).subarray(0, 255);
        const mem = new Uint8Array(ex.memory.buffer, buf, 256);
        mem.set(bytes);
        mem[bytes.length] = 0;
        fn('command')();
      }
    }

    const W = fn('get_width')();
    const H = fn('get_height')();
    const fbPtr = fn('get_fb')();
    const frameFn = fn('frame');

    const canvas = document.getElementById('screen');
    canvas.width = W;
    canvas.height = H;
    // Display size: the width of the page; the height follows from the aspect
    // ratio (style.css sets height: auto). An upright screen is narrowed so
    // that it fits the window together with the header.
    canvas.style.aspectRatio = `${W} / ${H}`;
    if (H > W) canvas.style.width = `min(100%, calc((100vh - 150px) * ${W / H}))`;
    const ctx = canvas.getContext('2d');
    const imgData = ctx.createImageData(W, H);
    const rgba = imgData.data;

    if (opts.pointer) setupPointerInput(canvas, W, H, fn);
    if (opts.keys && fn('buttons')) setupKeyInput(fn('buttons'));

    // FPS counter
    let frames = 0;
    let fpsTime = performance.now();

    const t0 = performance.now();
    function frame() {
      const t = (performance.now() - t0) / 1000;
      frameFn(t);

      // Re-create the view every frame in case the memory grows.
      // RGB565_SWAPPED on little-endian WebAssembly: byte 0 = RRRRRGGG,
      // byte 1 = GGGBBBBB
      const fb = new Uint8Array(ex.memory.buffer, fbPtr, W * H * 2);
      for (let i = 0, j = 0; i < W * H * 2; i += 2, j += 4) {
        const b0 = fb[i], b1 = fb[i + 1];
        rgba[j] = LUT5[b0 >> 3];
        rgba[j + 1] = LUT6[((b0 & 7) << 3) | (b1 >> 5)];
        rgba[j + 2] = LUT5[b1 & 31];
        rgba[j + 3] = 255;
      }
      ctx.putImageData(imgData, 0, 0);

      frames++;
      const now = performance.now();
      if (now - fpsTime >= 1000) {
        if (fpsEl) fpsEl.textContent = `${(frames * 1000 / (now - fpsTime)).toFixed(1)} fps`;
        frames = 0;
        fpsTime = now;
      }
      requestAnimationFrame(frame);
    }
    requestAnimationFrame(frame);
    if (statusEl) statusEl.textContent = sizeError;
  } catch (e) {
    if (statusEl) {
      statusEl.textContent = `Error: ${e.message} - this page does not work from file://.` +
        ' Serve it over HTTP, e.g. "python3 -m http.server -d docs".';
    }
    throw e;
  }
}

// ?screen=WxH (also W*H or WXH)
function parseScreenSize(params) {
  const value = params.get('screen');
  const m = value && /^\s*(\d+)\s*[xX*]\s*(\d+)\s*$/.exec(value);
  return m ? { w: parseInt(m[1], 10), h: parseInt(m[2], 10) } : null;
}

// One pointer (the first one down) in frame buffer pixels, plus the mouse
// hovering when the module takes it. style.css sets touch-action: none on
// the canvas, so touches do not scroll the page.
function setupPointerInput(canvas, W, H, fn) {
  const down = fn('pointer_down'), move = fn('pointer_move'), up = fn('pointer_up');
  const hover = fn('pointer_hover'), leave = fn('pointer_leave');
  let active = null;
  // offsetX / offsetY are relative to the padding box, which is the canvas
  // area scaled to clientWidth x clientHeight
  const pos = (e) => [
    Math.floor(e.offsetX * W / canvas.clientWidth),
    Math.floor(e.offsetY * H / canvas.clientHeight),
  ];
  canvas.addEventListener('pointerdown', (e) => {
    if (active !== null) return;
    active = e.pointerId;
    canvas.setPointerCapture(e.pointerId);
    down(...pos(e));
    e.preventDefault();
  });
  canvas.addEventListener('pointermove', (e) => {
    if (e.pointerId === active) {
      move(...pos(e));
    } else if (active === null && hover && e.pointerType === 'mouse') {
      hover(...pos(e));
    }
  });
  const release = (e) => {
    if (e.pointerId !== active) return;
    up();
    active = null;
  };
  canvas.addEventListener('pointerup', release);
  canvas.addEventListener('pointercancel', release);
  if (leave) {
    canvas.addEventListener('pointerleave', (e) => {
      if (active === null && e.pointerType === 'mouse') leave();
    });
  }
}

// The buttons of the application on the keyboard
function setupKeyInput(setButtons) {
  const BITS = { ArrowUp: 1, ArrowDown: 2, ArrowLeft: 4, ArrowRight: 8, z: 16, x: 32, a: 64, s: 128 };
  let held = 0;
  const on = (e, down) => {
    const bit = BITS[e.key.length === 1 ? e.key.toLowerCase() : e.key];
    if (!bit || e.ctrlKey || e.metaKey || e.altKey) return;
    held = down ? held | bit : held & ~bit;
    setButtons(held);
    e.preventDefault();
  };
  window.addEventListener('keydown', (e) => on(e, true));
  window.addEventListener('keyup', (e) => on(e, false));
  window.addEventListener('blur', () => { held = 0; setButtons(0); });
}
