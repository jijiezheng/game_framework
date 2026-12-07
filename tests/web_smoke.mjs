// Browser smoke test for the Emscripten Web build.
// Prerequisites: `bash build_web.sh`, an HTTP server on 127.0.0.1:8000 serving `web/`,
// and `playwright` installed in `web/` (`cd web && npm install`).
// Run: `node tests/web_smoke.mjs` (from the repository root).
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';

// playwright is a devDependency of web/package.json. Resolve it from there:
// this file lives in tests/, so plain ESM import would not see web/node_modules.
const requireFromWeb = createRequire(new URL('../web/package.json', import.meta.url));
const { chromium } = requireFromWeb('playwright');

const PAGE_URL = 'http://127.0.0.1:8000/index.html';
const NO_FONT_URL =
  process.env.WEB_SMOKE_NO_FONT_URL || 'http://127.0.0.1:8000/no-font/index.html';
const STORE_KEY = 'vn_framework_store:sdmc:/game_dev_save.json';
const CHROME = 'C:/Program Files/Google/Chrome/Application/chrome.exe';
const FRAME_MS = 400;

const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

function attachPageErrors(page) {
  const errors = [];
  page.on('pageerror', (error) => errors.push(String(error.message || error)));
  return errors;
}

function assertNoPageErrors(errors, where) {
  assert.deepEqual(errors, [], `${where}: unexpected pageerror`);
}

// Hash the PNG data URL (works with either a 2D or WebGL-backed SDL canvas) and
// decode it into an offscreen 2D canvas to check that the frame is not one color.
async function canvasSnapshot(page) {
  return page.evaluate(async () => {
    const canvas = document.querySelector('canvas');
    if (!canvas) {
      throw new Error('canvas element not found');
    }
    const url = canvas.toDataURL('image/png');
    const image = new Image();
    image.src = url;
    await image.decode();
    const tmp = document.createElement('canvas');
    tmp.width = image.naturalWidth;
    tmp.height = image.naturalHeight;
    const ctx = tmp.getContext('2d', { willReadFrequently: true });
    ctx.drawImage(image, 0, 0);
    const pixels = ctx.getImageData(0, 0, tmp.width, tmp.height).data;
    const r0 = pixels[0];
    const g0 = pixels[1];
    const b0 = pixels[2];
    const a0 = pixels[3];
    let uniform = true;
    for (let i = 4; i < pixels.length; i += 4) {
      if (
        pixels[i] !== r0 ||
        pixels[i + 1] !== g0 ||
        pixels[i + 2] !== b0 ||
        pixels[i + 3] !== a0
      ) {
        uniform = false;
        break;
      }
    }
    let hash = 2166136261;
    for (let i = 0; i < url.length; i += 1) {
      hash ^= url.charCodeAt(i);
      hash = Math.imul(hash, 16777619);
    }
    return {
      width: tmp.width,
      height: tmp.height,
      digest: (hash >>> 0).toString(16),
      uniform,
    };
  });
}

async function progressVisible(page) {
  const progress = page.locator('#progress');
  await progress.waitFor({ state: 'visible', timeout: 10000 });
  return progress;
}

async function confirmHidden(page, progress) {
  await page.waitForFunction(
    () => {
      const node = document.querySelector('#progress');
      if (!node) return true;
      const style = window.getComputedStyle(node);
      return style.display === 'none' || style.visibility === 'hidden';
    },
    null,
    { timeout: 10000 },
  );
  assert.equal(await progress.isVisible(), false, '#progress still visible after start');
}

async function startGame(browser, errors, url = PAGE_URL) {
  const page = await browser.newPage();
  const pageErrors = errors || attachPageErrors(page);
  await page.goto(url, { waitUntil: 'load', timeout: 30000 });
  assertNoPageErrors(pageErrors, `goto ${url}`);
  const progress = await progressVisible(page);
  await page.locator('#start').click({ timeout: 10000 });
  await confirmHidden(page, progress);
  await sleep(FRAME_MS);
  assertNoPageErrors(pageErrors, 'start click');
  return { page, errors: pageErrors };
}

// Playwright's `x` produces DOM KeyboardEvent.code === 'KeyX'.
async function pressCode(page, code) {
  const key = /^Key([A-Z])$/.exec(code);
  await page.keyboard.press(key ? key[1].toLowerCase() : code);
  await sleep(FRAME_MS);
}

async function pressSeveral(page, code, count) {
  for (let i = 0; i < count; i += 1) {
    await pressCode(page, code);
  }
}

async function run() {
  const browser = await chromium.launch({
    executablePath: CHROME,
    headless: true,
  });
  try {
    // 1. Load page; no pageerror.
    const page = await browser.newPage();
    const errors = attachPageErrors(page);
    await page.goto(PAGE_URL, { waitUntil: 'load', timeout: 30000 });
    assertNoPageErrors(errors, 'step 1: goto');
    console.log('[PASS] 1. page.goto without pageerror');

    // 2. #progress exists and starts visible.
    await progressVisible(page);
    console.log('[PASS] 2. #progress exists and is visible');

    // 3. Click #start; progress hides; canvas is not one solid color.
    const progress = page.locator('#progress');
    await page.locator('#start').click({ timeout: 10000 });
    await confirmHidden(page, progress);
    await sleep(FRAME_MS);
    const first = await canvasSnapshot(page);
    assert.equal(first.width, 1280, 'canvas logical width');
    assert.equal(first.height, 720, 'canvas logical height');
    assert.equal(first.uniform, false, 'step 3: canvas is a single color');
    console.log('[PASS] 3. start hides progress and canvas renders');

    // 4. Enter x3 advances the story: canvas digest changes.
    const beforeAdvance = first.digest;
    await pressSeveral(page, 'Enter', 3);
    const afterAdvance = await canvasSnapshot(page);
    assert.notEqual(afterAdvance.digest, beforeAdvance, 'step 4: Enter did not advance');
    console.log('[PASS] 4. Enter x3 changes canvas digest');

    // 5. KeyX opens the system menu: canvas digest changes.
    const beforeMenu = afterAdvance.digest;
    await pressCode(page, 'KeyX');
    const afterMenu = await canvasSnapshot(page);
    assert.notEqual(afterMenu.digest, beforeMenu, 'step 5: KeyX did not open the menu');
    console.log('[PASS] 5. KeyX changes canvas digest');

    // 6. Enter x2 saves: localStorage mirror key exists.
    await pressSeveral(page, 'Enter', 2);
    const saved = await page.evaluate((key) => localStorage.getItem(key), STORE_KEY);
    assert.ok(saved && saved.length > 0, `step 6: missing localStorage key ${STORE_KEY}`);
    assertNoPageErrors(errors, 'step 6');
    console.log('[PASS] 6. Enter x2 writes the localStorage save mirror');

    // 7. Reload, repeat 1-3, then KeyX -> Enter -> Enter: load page state is visible.
    await page.reload({ waitUntil: 'load', timeout: 30000 });
    assertNoPageErrors(errors, 'step 7: reload');
    const progress2 = await progressVisible(page);
    await page.locator('#start').click({ timeout: 10000 });
    await confirmHidden(page, progress2);
    await sleep(FRAME_MS);
    const restarted = await canvasSnapshot(page);
    assert.equal(restarted.uniform, false, 'step 7: canvas is a single color after reload');
    await pressCode(page, 'KeyX');
    await pressSeveral(page, 'Enter', 2);
    const loadPage = await canvasSnapshot(page);
    assert.equal(loadPage.uniform, false, 'step 7: load page canvas is blank');
    assert.notEqual(
      loadPage.digest,
      restarted.digest,
      'step 7: load page looks identical to the fresh title page',
    );
    const persisted = await page.evaluate((key) => localStorage.getItem(key), STORE_KEY);
    assert.ok(persisted, 'step 7: saved slot disappeared after reload');
    const diagnostics = await page.locator('#diagnostics').inputValue();
    assert.doesNotMatch(diagnostics, /FATAL|NO_FONT/, 'step 7: fatal diagnostics after load');
    // All game text lives in the canvas; the exact glyphs "已保存" are verified by
    // the manual checklist. Here the load-page state is asserted via canvas digest
    // plus persisted slot data because DOM text is intentionally absent.
    console.log('[PASS] 7. reload restores the save and the load page renders');

    // 8. Missing-font build: diagnostics show NO_FONT/FATAL and canvas is not black.
    const noFontPage = await browser.newPage();
    const noFontErrors = attachPageErrors(noFontPage);
    await noFontPage.goto(NO_FONT_URL, { waitUntil: 'load', timeout: 30000 });
    assertNoPageErrors(noFontErrors, 'step 8: goto missing-font build');
    const noFontStart = noFontPage.locator('#start');
    if (await noFontStart.isVisible().catch(() => false)) {
      await noFontStart.click({ timeout: 10000 });
    }
    // WASM init can take longer than FRAME_MS; wait for the diagnostics text
    // instead of sampling once at a fixed delay.
    await noFontPage.waitForFunction(
      () => /NO_FONT|FATAL/.test(document.querySelector('#diagnostics').value),
      null,
      { timeout: 15000 },
    );
    const noFontText = await noFontPage.locator('#diagnostics').inputValue();
    assert.match(noFontText, /NO_FONT|FATAL/, 'step 8: missing-font diagnostics not visible');
    const noFontCanvas = await canvasSnapshot(noFontPage);
    assert.equal(noFontCanvas.uniform, false, 'step 8: missing-font canvas is black/solid');
    console.log('[PASS] 8. missing-font build surfaces diagnostics without a black screen');

    assertNoPageErrors(errors, 'final');
    assertNoPageErrors(noFontErrors, 'final (no-font)');
    console.log('WEB_SMOKE_OK');
  } finally {
    await browser.close();
  }
}

run().catch((error) => {
  console.error(error && error.stack ? error.stack : error);
  process.exitCode = 1;
});
