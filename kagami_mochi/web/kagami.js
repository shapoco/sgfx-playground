// The page around the game (main.cpp): picture, sound, and the motion of the
// box, which is the phone itself or, without a motion sensor, the picture that
// the pointer drags about.
//   ?x=LINE  a command of the application (see ../README.md), any number of times
'use strict';
(async () => {
  const $ = (id) => document.getElementById(id);
  const box = $('box'), pen = box.getContext('2d', { alpha: false }), body = document.body;
  const touch = matchMedia('(pointer: coarse)').matches;
  const apple = /iPhone|iPad|iPod/.test(navigator.userAgent) || (/Mac/.test(navigator.userAgent) && navigator.maxTouchPoints > 1);
  $('how').textContent = touch ? 'このスマホは、鏡餅の部品が入った箱です。傾けたり振ったりして、積み上げてください。'
    : '画面の箱に、鏡餅の部品が入っています。箱をつかんで振って、積み上げてください。';
  $('note').textContent = touch ? '音が出ます。落とさないよう、しっかり持って振ってください。' : 'スマホで開くと、本体を振って遊べます。音が出ます。';

  // --- The game
  let ex = null, text = '';
  const wasi = new Proxy({
    fd_write(fd, iov, n, written) {
      const v = new DataView(ex.memory.buffer);
      let total = 0;
      for (let i = 0; i < n; i++) {
        const at = v.getUint32(iov + 8 * i, true), len = v.getUint32(iov + 8 * i + 4, true);
        text += new TextDecoder().decode(new Uint8Array(ex.memory.buffer, at, len).slice());
        total += len;
      }
      v.setUint32(written, total, true);
      for (let k; (k = text.indexOf('\n')) >= 0; text = text.slice(k + 1)) console.debug(text.slice(0, k));
      return 0;
    },
    clock_time_get(id, precision, out) {
      new DataView(ex.memory.buffer).setBigUint64(out, BigInt(Math.round(performance.now() * 1e6)), true);
      return 0;
    },
  }, { get: (t, name) => t[name] || (() => 0) });
  async function load() {
    const answer = await fetch('kagami_mochi.wasm');
    if (!answer.ok) throw new Error(answer.status);
    const { instance } = await WebAssembly.instantiate(await answer.arrayBuffer(),
      { wasi_snapshot_preview1: wasi, env: { emscripten_notify_memory_growth() {} } });
    ex = instance.exports;
    if (ex._initialize) ex._initialize();
    ex.app_init();
  }
  function command(line) {
    const bytes = new TextEncoder().encode(line).subarray(0, 255), at = new Uint8Array(ex.memory.buffer, ex.app_line(), 256);
    at.set(bytes), at[bytes.length] = 0;
    ex.app_command();
  }

  // --- Sound: each one a buffer, so that it starts at once and a slow frame does no harm
  let audio = null, out = null, buffers = [], fanfare = null, loud = true, voices = 0;
  function startAudio() {
    const Context = window.AudioContext || window.webkitAudioContext;
    if (!Context) return;
    audio = new Context({ latencyHint: 'interactive' });
    audio.resume();
    for (let n = 0; n < ex.app_sounds(); n++) {
      const length = ex.app_sound_length(n), from = new Int16Array(ex.memory.buffer, ex.app_sound(n), length);
      const buffer = audio.createBuffer(1, length, 24000), to = buffer.getChannelData(0);
      for (let i = 0; i < length; i++) to[i] = from[i] / 32768;
      buffers.push(buffer);
    }
    // Soft at the top, as sfx::mix() is; the shaper takes -1..1 for -4..4
    const down = audio.createGain(), shaper = audio.createWaveShaper(), curve = new Float32Array(4097);
    for (let i = 0; i < curve.length; i++) {
      const x = (i / 2048 - 1) * 4, a = Math.abs(x), over = a - 0.61;
      curve[i] = Math.sign(x) * (over > 0 ? 0.61 + over * 0.366 / (over + 0.366) : a);
    }
    down.gain.value = 0.25, shaper.curve = curve, out = audio.createGain();
    down.connect(shaper).connect(out).connect(audio.destination);
    out.input = down, out.gain.value = loud ? 1 : 0;
  }
  const RUIN = 8, FANFARE = 9;  // sfx::Sound
  function playCues() {
    for (let n; (n = ex.app_cue()) >= 0;) {
      if (!audio || audio.state !== 'running' || (voices >= 16 && n < RUIN)) continue;
      const source = audio.createBufferSource(), gain = audio.createGain();
      source.buffer = buffers[n], source.playbackRate.value = ex.app_cue_pitch(), gain.gain.value = ex.app_cue_volume();
      source.connect(gain).connect(out.input);
      voices++, source.onended = () => { voices--, gain.disconnect(); };
      source.start();
      if (n === FANFARE) fanfare = gain;
      if (n === RUIN && fanfare) fanfare.gain.setTargetAtTime(0.2, audio.currentTime, 0.05), fanfare = null;
    }
  }

  // --- The motion: readings as the sensor of the board gives them, x right, y
  // up, z out of the screen, in g (at rest the direction of up) and degrees per second
  let readings = [], seen = 0, sign = apple ? -1 : 1, votes = 0, up = null, home = 0;
  const angle = () => (screen.orientation ? screen.orientation.angle : window.orientation) || 0;
  function onOrientation(e) {
    if (e.beta === null) return;
    const b = e.beta * Math.PI / 180, c = e.gamma * Math.PI / 180;
    up = [-Math.cos(b) * Math.sin(c), Math.sin(b), Math.cos(b) * Math.cos(c)];
  }
  function onMotion(e) {
    const a = e.accelerationIncludingGravity, r = e.rotationRate;
    if (!a || a.x === null) return;
    seen++;
    // iPhones have reported gravity the other way round from the rest: ask the
    // orientation, which is the same everywhere, instead of trusting the name
    const size = Math.hypot(a.x, a.y, a.z);
    if (up && size > 8.5 && size < 11) {
      const same = (a.x * up[0] + a.y * up[1] + a.z * up[2]) / size;
      if (Math.abs(same) > 0.8) votes = Math.max(-8, Math.min(8, votes + Math.sign(same)));
      if (Math.abs(votes) >= 5) sign = Math.sign(votes);
    }
    const k = sign / 9.80665, w = r && r.alpha !== null ? [r.alpha, r.beta, r.gamma] : [0, 0, 0];
    // The box keeps the way up it had at the start
    const t = home * Math.PI / 180, c = Math.cos(t), s = Math.sin(t);
    readings.push([(a.x * c - a.y * s) * k, (a.x * s + a.y * c) * k, a.z * k, w[0] * c - w[1] * s, w[0] * s + w[1] * c, w[2]]);
  }
  // ... also when the browser turns the page over: the picture turns back
  function keepUpright() { if (!body.classList.contains('drag')) box.style.transform = `rotate(${home - angle()}deg)`; }

  // Without a sensor: the picture hangs on the pointer by a spring, and what
  // is in it feels how it moves
  const drag = { x: 0, y: 0, vx: 0, vy: 0, tx: 0, ty: 0, roll: 0, aim: 0, from: null, left: 0 };
  function startDrag() {
    body.classList.add('drag');
    box.onpointerdown = (e) => {
      box.setPointerCapture(e.pointerId);
      drag.from = [e.clientX - drag.tx, e.clientY - drag.ty], body.classList.add('held');
    };
    box.onpointermove = (e) => {
      if (!drag.from) return;
      const most = box.clientWidth * 0.45, hold = (v) => Math.max(-most, Math.min(most, v));
      drag.tx = hold(e.clientX - drag.from[0]), drag.ty = hold(e.clientY - drag.from[1]);
    };
    box.onpointerup = box.onpointercancel = () => { drag.from = null, drag.tx = drag.ty = 0, body.classList.remove('held'); };
    addEventListener('wheel', (e) => { drag.aim += Math.max(-60, Math.min(60, e.deltaY)) * 0.3; }, { passive: true });
    addEventListener('keydown', (e) => {
      if (e.key === 'ArrowLeft') drag.aim -= 15;
      if (e.key === 'ArrowRight') drag.aim += 15;
    });
  }
  function moveDrag(dt) {
    const STEP = 1 / 120, cm = box.clientWidth / 20, SPRING = 900, BRAKE = 38, RAD = Math.PI / 180;
    drag.left += dt;
    for (; drag.left >= STEP; drag.left -= STEP) {
      const ax = (drag.tx - drag.x) * SPRING - drag.vx * BRAKE, ay = (drag.ty - drag.y) * SPRING - drag.vy * BRAKE;
      drag.vx += ax * STEP, drag.vy += ay * STEP, drag.x += drag.vx * STEP, drag.y += drag.vy * STEP;
      const turn = Math.max(-300, Math.min(300, (drag.aim - drag.roll) * 9));  // degrees per second, clockwise
      drag.roll += turn * STEP;
      const most = (g) => Math.max(-5, Math.min(5, g));
      const right = most(ax / cm / 981), over = 1 + most(-ay / cm / 981), c = Math.cos(drag.roll * RAD), s = Math.sin(drag.roll * RAD);
      readings.push([right * c - over * s, right * s + over * c, 0, 0, 0, -turn]);
    }
    box.style.transform = `translate(${drag.x}px, ${drag.y}px) rotate(${drag.roll}deg)`;
  }

  // --- The start
  async function askForMotion() {
    const ask = async (type) => {
      if (!type) return false;
      if (typeof type.requestPermission !== 'function') return true;
      try { return await type.requestPermission() === 'granted'; } catch (e) { return false; }
    };
    // Both at once, while the tap still counts
    const [motion] = await Promise.all([ask(window.DeviceMotionEvent), ask(window.DeviceOrientationEvent)]);
    addEventListener('devicemotion', onMotion), addEventListener('deviceorientation', onOrientation);
    // (whatever the answer was: what counts is whether readings come)
    for (let i = 0; i < (motion ? 15 : 3) && seen < 3; i++) await new Promise((r) => setTimeout(r, 100));
    return seen >= 3;
  }
  let lock = null;
  async function stayAwake() {
    try { lock = await navigator.wakeLock.request('screen'); } catch (e) { /* then the screen goes dark in time */ }
  }
  let hintTimer = 0;
  function hint(words, seconds) {
    clearTimeout(hintTimer);
    $('hint').textContent = words;
    if (seconds) hintTimer = setTimeout(() => { $('hint').textContent = ''; }, seconds * 1000);
  }
  const lines = new URLSearchParams(location.search).getAll('x');
  $('start').onclick = async () => {
    $('start').disabled = true;
    startAudio();
    const asked = askForMotion();
    home = angle();
    const sensor = await asked;
    if (sensor && !apple && document.documentElement.requestFullscreen) {
      // Shaking must not turn the page over; only a full screen can be held
      try {
        await document.documentElement.requestFullscreen({ navigationUI: 'hide' });
        await screen.orientation.lock(screen.orientation.type);
      } catch (e) { /* keepUpright() */ }
    }
    if (sensor) hint(apple ? '傾けて、振って、積み上げる。画面が回るときは「画面の向きのロック」をオンに' : '傾けて、振って、積み上げる', 8);
    else startDrag(), hint(touch ? 'センサーを使えないので、箱を指で動かしてください。Safari や Chrome で開き直し、センサーを許可すると、本体を振って遊べます'
      : '箱をドラッグして振る。ホイールか ← → キーで傾ける', touch ? 12 : 8);
    readings = [];
    command('reset');
    for (const line of lines) command(line);
    stayAwake();
    body.classList.add('playing');
    keepUpright();
  };
  $('again').onclick = () => { drag.aim = Math.round(drag.aim / 360) * 360, command('reset'); };
  $('sound').onclick = () => {
    loud = !loud;
    if (audio) audio.resume(), out.gain.value = loud ? 1 : 0;
    $('sound').textContent = loud ? '音 オン' : '音 オフ', $('sound').setAttribute('aria-pressed', loud);
  };
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) { if (audio) audio.suspend(); return; }
    if (audio) audio.resume();
    if (body.classList.contains('playing')) stayAwake();
  });
  // (a call or another application may have stopped it)
  addEventListener('pointerdown', () => { if (audio && audio.state !== 'running') audio.resume(); });
  if (screen.orientation) screen.orientation.addEventListener('change', keepUpright);
  addEventListener('orientationchange', keepUpright);

  try {
    await load();
  } catch (e) {
    console.error(e);
    $('start').textContent = '読み込めませんでした';
    $('note').textContent = '通信を確かめて、ページを読み込み直してください。';
    return;
  }
  $('start').disabled = false, $('start').textContent = 'はじめる';
  let last = 0, time = 0;
  function frame(now) {
    const dt = Math.min((now - last) / 1000, 0.1);
    last = now, time += dt;
    if (body.classList.contains('drag')) moveDrag(dt);
    const some = readings.slice(-32);
    readings = [];
    new Float32Array(ex.memory.buffer, ex.app_motion(), 32 * 6).set(some.flat());
    const at = ex.app_frame(time, some.length);
    pen.putImageData(new ImageData(new Uint8ClampedArray(ex.memory.buffer, at, 480 * 480 * 4), 480, 480), 0, 0);
    playCues();
    requestAnimationFrame(frame);
  }
  requestAnimationFrame((now) => { last = now, frame(now); });
})();
