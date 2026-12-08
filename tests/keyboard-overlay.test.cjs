const { equal } = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { join } = require('node:path');
const { test } = require('node:test');
const { runInContext, createContext } = require('node:vm');

const html = readFileSync(join(__dirname, '../Keyboard.html'), 'utf8');
const script = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].at(-1)[1];
const overlayConfig = readFileSync(join(__dirname, '../OverlayConfig.js'), 'utf8');
const disconnected = { connected: false };
const controller = { connected: true, active: 'controller' };
const mouse = { connected: true, active: 'desktop', mouseActivity: 40 };
const keyboard = { connected: true, active: 'desktop', keyboardActivity: 56 };

function element() {
  const classes = new Set();
  return {
    children: [], dataset: {}, style: { setProperty() {} },
    classList: {
      add: name => classes.add(name),
      has: name => classes.has(name),
      toggle: (name, enabled) => enabled ? classes.add(name) : classes.delete(name)
    },
    append(child) { this.children.push(child); }
  };
}

async function overlay({ glow = true, idleMs = 100, integration = false, initial = {} } = {}) {
  const panel = element();
  const wrapper = element();
  let time = 0;
  let id = 0;
  let state = initial;
  const timers = new Map();
  const context = createContext({
    location: { protocol: 'http:' }, AbortSignal,
    CSS: { supports: () => true }, innerWidth: 640, innerHeight: 242,
    addEventListener() {},
    document: {
      querySelector: selector => selector === '.overlay' ? wrapper : panel,
      createElement: element
    },
    performance: { now: () => time },
    setTimeout(callback, delay) {
      timers.set(++id, { callback, at: time + delay });
      return id;
    },
    clearTimeout: timer => timers.delete(timer),
    async fetch(url) {
      if (url === '/config') {
        return { ok: true, json: async () => ({
          'FlydigiOBSlink Integration': integration,
          keyboard: { glow: { enabled: glow }, autoHide: { enabled: true, idleMs } }
        }) };
      }
      equal(url, '/keys');
      if (!state) return { ok: false };
      return { ok: true, json: async () => ({
        session: 'one', pressed: [], caps: false, pressCounts: {}, integration: disconnected, ...state
      }) };
    }
  });
  runInContext(overlayConfig, context);
  await runInContext(script.replace('if (location.protocol !== \'file:\') start();', 'start();'), context);
  async function advance(to) {
    while (true) {
      const [nextId, next] = [...timers].sort((a, b) => a[1].at - b[1].at)[0] ?? [];
      if (!next || next.at > to) break;
      timers.delete(nextId);
      time = next.at;
      await next.callback();
      // poll schedules the next timer after the mocked fetch resolves.
      await new Promise(setImmediate);
    }
    time = to;
  }
  await new Promise(setImmediate);
  return {
    advance, send(snapshot) { state = snapshot; },
    key: code => panel.children.flatMap(row => row.children).find(k => k.dataset.key === code).classList,
    hidden: () => wrapper.style.transform === 'translateY(100%)',
    connected: () => panel.dataset.connected === 'true'
  };
}

test('8 ms tap between 16 ms polls compresses and glows, then releases once', async () => {
  const ui = await overlay({ idleMs: 2 });
  await ui.advance(4);
  ui.send({ pressed: [65], pressCounts: { 65: 1 } });
  await ui.advance(12);
  ui.send({ pressCounts: { 65: 1 } });
  equal(ui.key(65).has('pressed'), false);
  equal(ui.hidden(), true);
  await ui.advance(16);
  equal(ui.key(65).has('pressed'), true);
  equal(ui.key(65).has('active'), true);
  equal(ui.hidden(), false);
  await ui.advance(64);
  equal(ui.key(65).has('pressed'), true);
  await ui.advance(80);
  equal(ui.key(65).has('active'), false);
  await ui.advance(82);
  equal(ui.hidden(), true);
  await ui.advance(96);
  equal(ui.key(65).has('pressed'), false);
});

test('held keys and Caps Lock retain their behavior', async () => {
  const ui = await overlay({ initial: { caps: true, pressed: [65], pressCounts: { 65: 3 } } });
  equal(ui.key(20).has('active'), true);
  equal(ui.key(20).has('pressed'), false);
  equal(ui.key(65).has('pressed'), true);
  ui.send({ caps: true, pressed: [65], pressCounts: { 65: 3 } });
  await ui.advance(64);
  equal(ui.key(65).has('pressed'), true);
  ui.send({ caps: true, pressCounts: { 65: 3 } });
  await ui.advance(80);
  equal(ui.key(65).has('pressed'), false);
  equal(ui.key(20).has('active'), true);
  ui.send({ caps: false, pressCounts: { 20: 1, 65: 3 } });
  await ui.advance(96);
  equal(ui.key(20).has('pressed'), true);
  await ui.advance(160);
  equal(ui.key(20).has('active'), false);
});

test('startup, reconnect and session changes baseline existing counts', async () => {
  const ui = await overlay({ initial: { pressCounts: { 65: 10 } } });
  equal(ui.key(65).has('pressed'), false);
  ui.send({ pressCounts: { 65: 11 } });
  await ui.advance(16);
  equal(ui.key(65).has('pressed'), true);
  ui.send(null);
  await ui.advance(32);
  equal(ui.connected(), false);
  equal(ui.key(65).has('pressed'), false);
  ui.send({ pressCounts: { 65: 50 } });
  await ui.advance(382);
  equal(ui.connected(), true);
  equal(ui.key(65).has('pressed'), false);
  ui.send({ session: 'two', pressCounts: { 65: 1 } });
  await ui.advance(398);
  equal(ui.key(65).has('pressed'), false);
});

test('multiple counters and wrapping are detected with glow disabled', async () => {
  const ui = await overlay({ glow: false, initial: { pressCounts: { 65: 2147483647 } } });
  ui.send({ pressCounts: { 68: 2 } });
  await ui.advance(16);
  for (const key of [65, 68]) {
    equal(ui.key(key).has('pressed'), true);
    equal(ui.key(key).has('active'), false);
  }
});

test('controller ownership blocks tap wakeup until keyboard wins the handoff', async () => {
  const ui = await overlay({ integration: true, initial: { integration: controller } });
  equal(ui.hidden(), true);
  ui.send({ pressCounts: { 65: 1 }, integration: controller });
  await ui.advance(16);
  equal(ui.hidden(), true);
  ui.send({ pressCounts: { 65: 1 }, integration: mouse });
  await ui.advance(32);
  equal(ui.hidden(), true);
  ui.send({ pressCounts: { 65: 1 }, integration: keyboard });
  await ui.advance(48);
  equal(ui.hidden(), false);
});

test('an off-monitor transition clears a tap and only a new accepted tap wakes the keyboard', async () => {
  const ui = await overlay();
  ui.send({ pressCounts: { 65: 1 } });
  await ui.advance(16);
  equal(ui.key(65).has('pressed'), true);

  ui.send({ cursorAllowed: false, pressCounts: { 65: 1 } });
  await ui.advance(32);
  equal(ui.key(65).has('pressed'), false);
  equal(ui.hidden(), true);

  ui.send({ cursorAllowed: true, caps: true, pressCounts: { 65: 1 } });
  await ui.advance(48);
  equal(ui.hidden(), true);

  ui.send({ cursorAllowed: true, caps: true, pressCounts: { 65: 2 } });
  await ui.advance(64);
  equal(ui.key(65).has('pressed'), true);
  equal(ui.hidden(), false);
});
