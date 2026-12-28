#pragma once

namespace Simulator
{
    /// A stand-in for the front panel: the screen's own pixels, the knob, and the two buttons
    inline constexpr const char* PANEL_PAGE = R"html(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Front Panel (Simulated)</title>
<style>
  body { margin: 0; min-height: 100vh; display: grid; place-content: center; background: #1b1f26; color: #e8edf5; font: 16px system-ui, sans-serif; }
  main { width: min(40rem, 94vw); box-sizing: border-box; padding: 1.25rem; border-radius: 12px; background: #333a45; }
  h1 { margin: 0 0 1rem; font-size: 1rem; font-weight: 600; }
  canvas { display: block; width: 100%; image-rendering: pixelated; border-radius: 4px; background: #06080c; }
  canvas.dimmed { opacity: .35; }
  .controls { display: flex; flex-wrap: wrap; justify-content: space-between; align-items: center; gap: 1rem; margin-top: 1rem; }
  .knob { display: flex; align-items: center; gap: .5rem; }
  button { min-width: 48px; min-height: 48px; padding: 0 1rem; border: 2px solid #8b95a5; border-radius: 8px; background: #1b1f26; color: inherit; font: inherit; font-weight: 600; cursor: pointer; }
  button:focus-visible { outline: 3px solid #7ab8ff; outline-offset: 2px; }
  #press { width: 92px; height: 92px; border-radius: 50%; }
  #start { background: #17653a; border-color: #4fcf86; }
  #stop { background: #97231d; border-color: #ff9088; }
  p { margin: 1rem 0 0; font-size: .875rem; color: #c3cbd8; }
  #lost { color: #ffb1ab; font-weight: 600; }
  .hidden { position: absolute; width: 1px; height: 1px; overflow: hidden; clip-path: inset(50%); }
</style>
</head>
<body>
<main>
  <h1>Front Panel (Simulated)</h1>
  <canvas id="screen" width="128" height="64" role="img" aria-label="Screen" aria-describedby="text"></canvas>
  <pre id="text" class="hidden"></pre>
  <div class="controls">
    <div class="knob" id="knob">
      <button id="left" aria-label="Turn the knob left">&#8634;</button>
      <button id="press" aria-label="Press the knob">MENU</button>
      <button id="right" aria-label="Turn the knob right">&#8635;</button>
    </div>
    <div class="knob">
      <button id="start">START</button>
      <button id="stop">STOP</button>
    </div>
  </div>
  <p>Scroll over the knob to turn it. Turning it quickly moves further.</p>
  <p id="lost" role="alert" hidden>The simulator isn't answering. This picture may be old.</p>
</main>
<script>
  const get = id => document.getElementById(id);
  const screen = get('screen');
  const picture = screen.getContext('2d');
  let latest = 0;

  function show(panel) {
    const image = picture.createImageData(128, 64);
    for (let y = 0; y < 64; y++) {
      for (let x = 0; x < 128; x++) {
        const at = (Math.floor(y / 8) * 128 + x) * 2;
        const isOn = parseInt(panel.pixels.slice(at, at + 2), 16) >> (y % 8) & 1;
        image.data.set(isOn ? [235, 243, 255, 255] : [6, 8, 12, 255], (y * 128 + x) * 4);
      }
    }
    picture.putImageData(image, 0, 0);
    screen.classList.toggle('dimmed', panel.isDimmed);
    if (get('text').textContent !== panel.text) get('text').textContent = panel.text;
  }

  // Answers can arrive out of order, so an older one is dropped
  async function ask(path, method) {
    const request = ++latest;
    try {
      const reply = await fetch(path, { method, signal: AbortSignal.timeout(2000) });
      const panel = await reply.json();
      if (request === latest) show(panel);
      get('lost').hidden = true;
    } catch {
      get('lost').hidden = false;
    }
  }

  const use = action => ask('/api/panel/' + action, 'POST');
  for (const id of ['left', 'press', 'right', 'start', 'stop']) get(id).addEventListener('click', () => use(id));
  get('knob').addEventListener('wheel', event => {
    event.preventDefault();
    if (event.deltaY !== 0) use(event.deltaY > 0 ? 'right' : 'left');
  }, { passive: false });

  async function follow() {
    await ask('/api/panel', 'GET');
    setTimeout(follow, 100);
  }
  follow();
</script>
</body>
</html>
)html";
}
