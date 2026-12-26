#!/usr/bin/env node
// Plays the built web app in a browser, with a stand-in for the plugin, and checks the MIDI.
//
//   node cef/web/test.mjs <folder made by build.mjs> [folder for screenshots]
//
// Needs Playwright and its Chromium.
import assert from "node:assert/strict";
import { mkdirSync, readFileSync } from "node:fs";
import { createServer } from "node:http";
import { extname, join, normalize } from "node:path";
import { createRequire } from "node:module";

const { chromium } = createRequire(import.meta.url)("playwright");
const [folder, pictures] = process.argv.slice(2);
if (pictures) mkdirSync(pictures, { recursive: true });
const TYPES = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".css": "text/css",
  ".svg": "image/svg+xml",
  ".wasm": "application/wasm",
};
const saved = { "thereminen:settings:v1": JSON.stringify({ midiChordChannel: 5 }) };
const server = createServer((request, response) => {
  const path = normalize(new URL(request.url, "http://x").pathname);
  if (path === "/plugin/state.js")
    return response
      .writeHead(200, { "content-type": TYPES[".js"] })
      .end(`window.spaceminState = ${JSON.stringify(saved)};`);
  try {
    const file = readFileSync(join(folder, path === "/" ? "index.html" : path));
    response.writeHead(200, { "content-type": TYPES[extname(path)] ?? TYPES[".html"] }).end(file);
  } catch {
    response.writeHead(404).end();
  }
}).listen(0);
await new Promise((resolve) => server.once("listening", resolve));

const browser = await chromium.launch({
  args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"],
});
const context = await browser.newContext({
  viewport: { width: 960, height: 640 },
  deviceScaleFactor: 2,
  locale: "en-US",
});
const page = await context.newPage();
const problems = [];
page.on("pageerror", (e) => problems.push(String(e)));
await page.addInitScript(() => {
  window.sent = [];
  window.cefQuery = ({ request, persistent, onSuccess }) => {
    if (persistent) window.host = onSuccess;
    else window.sent.push(request);
    return 1;
  };
});
const take = async () =>
  (await page.evaluate(() => window.sent.splice(0)))
    .filter((r) => r.startsWith("midi "))
    .flatMap((r) => r.slice(5).split(";"))
    .map((m) => m.split(",").map((v) => (v === "" ? null : Number(v))));
const notes = (midi, status) => midi.filter(([s]) => (s & 0xf0) === status);
const shot = (name) => pictures && page.screenshot({ path: join(pictures, `${name}.png`) });

await page.goto(`http://localhost:${server.address().port}/?sw=off`);
await page.getByRole("button", { name: "Play by touch" }).waitFor();
await shot("start");
await page.getByRole("button", { name: "Play by touch" }).click();
await page.getByTestId("note").waitFor();

// The theremin, with the mouse near the rod.
await take();
await page.mouse.move(680, 400);
await page.mouse.down();
await page.waitForTimeout(400);
await page.mouse.move(620, 400, { steps: 20 });
await page.waitForTimeout(200);
await shot("playing");
await page.mouse.up();
await page.waitForTimeout(400);
let midi = await take();
const on = notes(midi, 0x90);
assert(on.length > 1, "dragging the mouse plays several notes");
assert.equal(on.length, notes(midi, 0x80).length, "every note ends");
assert(
  midi.some(([s, a, , , port]) => s === 0xb1 && a === 11 && port === 1),
  "the volume is sent as expression",
);
assert(on.every(([s, , , , port]) => s === 0x91 && port === 1), "from the right hand");

// The computer keyboard.
await page.keyboard.press("a");
midi = await take();
assert.deepEqual(midi.map((m) => m.slice(0, 2)), [[0x91, 60], [0x81, 60]]);

// Chords on the host's beat: 120 BPM, and the transport told every 20 ms like the plugin does.
await page.evaluate(() => {
  window.host(
    `state ${JSON.stringify({
      "thereminen:settings:v1": JSON.stringify({ chordsOn: true, midiChordChannel: 5 }),
    })}`,
  );
  const start = performance.now() - 5100;
  window.transport = setInterval(() => {
    const beat = ((performance.now() - start) / 500).toFixed(6);
    window.host(`transport 1 120 ${beat} ${Math.floor(beat / 4) * 4} 4 4 0`);
  }, 20);
});
await page.waitForTimeout(300);
await take();
await page.mouse.move(680, 400);
await page.mouse.down();
await page.waitForTimeout(1500);
await shot("chords");
midi = await take();
const chord = midi.filter(([s]) => s === 0x94);
assert(chord.length >= 3, "a chord plays on the channel from the project");
for (const [, , , at, port] of chord) {
  assert.equal(port, 1, "from the right hand");
  assert(at !== null && at % 1 === 0, `on a beat, not at ${at}`);
}
await page.mouse.up();
await page.waitForTimeout(700);

// The volume hand, with the mouse over the loop on the left: a riff on the left hand's output.
await take();
await page.mouse.move(150, 400);
await page.mouse.down();
await page.waitForTimeout(1500);
await page.mouse.up();
await page.waitForTimeout(700);
midi = await take();
const riff = notes(midi, 0x90).filter(([, , , , port]) => port === 0);
assert(riff.length >= 2, "the left hand plays a melody on its own output");
assert(riff.every(([s]) => s === 0x90), "on channel 1");
assert.equal(riff.length, notes(midi, 0x80).filter(([, , , , port]) => port === 0).length);

// Only the left hand: nothing from the right one.
await page.evaluate(() =>
  window.host(
    `state ${JSON.stringify({ "thereminen:settings:v1": JSON.stringify({ midiHands: "left" }) })}`,
  ),
);
await page.waitForTimeout(300);
await take();
await page.keyboard.press("a");
await page.mouse.move(680, 400);
await page.mouse.down();
await page.waitForTimeout(400);
await page.mouse.up();
assert.deepEqual(notes(await take(), 0x90), []);
await page.evaluate(() => window.host(`state {}`));
await page.waitForTimeout(300);

// Mute lets go of everything.
await take();
await page.keyboard.down("a");
await page.getByRole("button", { name: "Mute MIDI" }).click();
await page.keyboard.up("a");
midi = await take();
assert.deepEqual(midi.map((m) => m.slice(0, 2)), [[0x91, 60], [0x81, 60]]);
await page.getByRole("button", { name: "Unmute MIDI" }).click();

await page.getByRole("button", { name: "Settings", exact: true }).click();
await page.getByText("Channels, pitch bend", { exact: false }).click();
await page.getByText("Host tempo: 120 BPM").waitFor();
await shot("settings");
assert.equal(await page.getByText("GRAINS").count(), 0, "nothing that makes sound is left");
await page.evaluate(() => clearInterval(window.transport));

assert.deepEqual(problems, []);
await browser.close();
server.close();
console.log("The web app sends the right MIDI");
