import assert from 'node:assert/strict';
import test from 'node:test';
import { waitForDosPrompt } from './browser.mjs';

test('screen reads start after the WASM core boots and wait for the DOS prompt', () => {
 const page = { waitForFunction(predicate, options) {
  assert.equal(options.timeout, 60000);
  globalThis.window = {};
  try {
   assert.ok(!predicate());
   let booted = false, line = 'Starting DOS';
   globalThis.window.np2debug = { np2: {
    isBooted: () => booted,
    getScreenText: () => { assert.ok(booted); return { lines: [line] }; },
   } };
   assert.ok(!predicate());
   booted = true;
   assert.ok(!predicate());
   line = ' A> ';
   assert.ok(predicate());
  } finally { delete globalThis.window; }
 } };
 waitForDosPrompt(page, 60000);
});
