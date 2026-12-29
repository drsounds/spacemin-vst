#!/usr/bin/env node
// Plays the built web app in a browser, with a stand-in for the plugin, and checks the MIDI.
//
//   node cef/web/test.mjs <folder made by build.mjs> [folder for screenshots]
//
// Needs Playwright and its Chromium.
import assert from "node:assert/strict";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { createRequire } from "node:module";
import { tmpdir } from "node:os";
import { extname, join, normalize } from "node:path";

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

/** A voice that hums these notes, one after the other with a breath between them, as a WAV file. */
function hum(tune, seconds) {
  const rate = 48000;
  const each = seconds * rate;
  const sound = Buffer.alloc(44 + tune.length * each * 2);
  sound.write("RIFF", 0);
  sound.writeUInt32LE(sound.length - 8, 4);
  sound.write("WAVEfmt ", 8);
  sound.writeUInt32LE(16, 16);
  sound.writeUInt16LE(1, 20);
  sound.writeUInt16LE(1, 22);
  sound.writeUInt32LE(rate, 24);
  sound.writeUInt32LE(rate * 2, 28);
  sound.writeUInt16LE(2, 32);
  sound.writeUInt16LE(16, 34);
  sound.write("data", 36);
  sound.writeUInt32LE(sound.length - 44, 40);
  for (let i = 0; i < tune.length * each; i++) {
    const at = (i % each) / each;
    const loud = Math.min(1, at * 20, Math.max(0, (0.85 - at) * 20));
    const phase = (2 * Math.PI * 440 * 2 ** ((tune[Math.floor(i / each)] - 69) / 12) * i) / rate;
    const wave = Math.sin(phase) + 0.4 * Math.sin(2 * phase) + 0.2 * Math.sin(3 * phase);
    sound.writeInt16LE(Math.round(9000 * loud * wave), 44 + i * 2);
  }
  return sound;
}
const media = mkdtempSync(join(tmpdir(), "spacemin-"));
writeFileSync(join(media, "voice.wav"), hum([60, 64, 67, 64], 0.5));

/** A browser whose camera shows this picture. */
const launch = (picture) => {
  const film = join(media, `${picture}.mjpeg`);
  const photo = readFileSync(new URL(`testdata/${picture}.jpg`, import.meta.url));
  writeFileSync(film, Buffer.concat(Array(10).fill(photo)));
  return chromium.launch({ args: [...ARGUMENTS, `--use-file-for-fake-video-capture=${film}`] });
};
const ARGUMENTS = [
  "--use-angle=swiftshader",
  "--enable-unsafe-swiftshader",
  "--use-fake-ui-for-media-stream",
  "--use-fake-device-for-media-stream",
  `--use-file-for-fake-audio-capture=${join(media, "voice.wav")}`,
  // As in the plugin.
  "--disable-audio-output",
  "--autoplay-policy=no-user-gesture-required",
];
const problems = [];
/** A page with a stand-in for the plugin around it. */
async function newPage(browser) {
  const context = await browser.newContext({
    viewport: { width: 960, height: 640 },
    deviceScaleFactor: 2,
    locale: "en-US",
  });
  const page = await context.newPage();
  page.on("pageerror", (e) => problems.push(String(e)));
  await page.addInitScript(() => {
    window.sent = [];
    window.cefQuery = ({ request, persistent, onSuccess }) => {
      if (persistent) window.host = onSuccess;
      else window.sent.push(request);
      return 1;
    };
  });
  return page;
}
let browser = await launch("body");
let page = await newPage(browser);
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
await page.getByRole("button", { name: "Back to all settings" }).click();
await page.getByText("GENERAL", { exact: true }).click();
await page.getByRole("button", { name: "Licenses and source code" }).click();
const licenses = page.getByRole("dialog").getByText("Copyright (c) Meta");
await licenses.waitFor();
for (const name of ["three", "react", "@tensorflow/tfjs-core", "@mediapipe/tasks-vision", "Bungalow Sans"])
  assert.ok((await licenses.innerText()).includes(`\n${name}`), `the licenses name ${name}`);
await page.getByRole("button", { name: "Close", exact: true }).click();
await page.getByRole("button", { name: "Close settings" }).first().click();

/** As when a project is loaded. */
const load = (settings, more = {}) =>
  page.evaluate(
    (state) => window.host(`state ${JSON.stringify(state)}`),
    { "thereminen:settings:v1": JSON.stringify(settings), ...more },
  );
/** Asks again until there is an answer. */
async function until(what, ask, seconds = 60) {
  for (const end = Date.now() + seconds * 1000; Date.now() < end; ) {
    const answer = await ask();
    if (answer) return answer;
    await page.waitForTimeout(100);
  }
  throw new Error(`No ${what} within ${seconds} seconds`);
}
const state = () => page.evaluate(() => window.spaceminState);

// Humming: the voice plays chords and a melody on the host's beat, on a channel of its own.
const humming = { chordsOn: true, humOn: true, humHeadphones: true };
await take();
await load(humming);
await page.getByTestId("hum").filter({ hasText: /^[CEG]/ }).waitFor();
await page.waitForTimeout(3000);
await shot("humming");
midi = await take();
const sung = midi.filter(([s]) => s === 0x93);
assert(sung.length >= 3, `the voice plays on channel 4: ${JSON.stringify(midi)}`);
for (const [, note, , at, port] of sung) {
  assert.equal(port, 1, "on the second output");
  assert([0, 4, 7].includes(note % 12), `one of the notes that were hummed, not ${note}`);
  assert(at !== null && at % 0.5 === 0, `on a half beat, not at ${at}`);
}
assert(midi.some(([s]) => s === 0x92), "and brings chords");

// A hummed phrase becomes a song, which is saved in the project.
await page.getByRole("button", { name: "Hum a phrase" }).click();
await page.waitForTimeout(4500);
await page.getByRole("button", { name: "Finish the phrase" }).click();
// The network that hears the notes is slow without a graphics card.
await page
  .getByRole("button", { name: "Stop the song" })
  .waitFor({ timeout: 300_000 })
  .catch(async (e) => {
    await shot("no-song");
    throw new Error(`No song: ${await page.getByTestId("hum").innerText()}`, { cause: e });
  });
const song = (await state())["thereminen:hum-song:v1"];
assert(JSON.parse(song).notes.length >= 4, `a song of the phrase: ${song}`);
await load({ ...humming, humRole: "chords" }, { "thereminen:hum-song:v1": song });
await page.waitForTimeout(300);
await take();
await page.waitForTimeout(4000);
await shot("song");
midi = await take();
assert(midi.filter(([s]) => s === 0x93).length >= 4, "the song plays on channel 4");
for (const [, , , at] of midi.filter(([s]) => s === 0x93))
  assert(at !== null && at % 0.5 === 0, `on a half beat, not at ${at}`);

// Another project has another song, or none.
await load(humming);
await page.getByRole("button", { name: "Stop the song" }).waitFor({ state: "detached" });
await page.getByRole("button", { name: "Play the song" }).waitFor({ state: "detached" });
await load(humming, { "thereminen:hum-song:v1": song });
await page.getByRole("button", { name: "Play the song" }).waitFor();
await load({});
await page.waitForTimeout(500);
await page.evaluate(() => clearInterval(window.transport));

// Bodymin: the fake camera shows a whole person.
await page.reload();
await page.getByRole("button", { name: "Play with camera" }).click();
await page.getByRole("button", { name: "Turn camera off" }).waitFor();
await take();
await load({ bodyminOn: true, bodyminStill: 60, tuningCorrection: 100 });
await page
  .getByTestId("bodymin")
  .filter({ hasText: /Still|Moving|Bending|Sitting|Playing|Turned/ })
  .waitFor({ timeout: 60_000 });
midi = await until("note from the body", async () => {
  const heard = await take();
  return notes(heard, 0x90).length > 0 && heard;
});
await shot("bodymin");
assert(notes(midi, 0x90).every(([s, , , , port]) => s === 0x91 && port === 1), "as the theremin");
await load({});
// Its sound fades by the frame, and frames are slow without a graphics card.
await until("end to every note", async () => {
  midi = [...midi, ...(await take())];
  return notes(midi, 0x90).length === notes(midi, 0x80).length;
});
await page.waitForTimeout(500);
assert.deepEqual(notes(await take(), 0x90), [], "and nothing starts again");
await browser.close();

// The fingers of a whole body: a raised left hand with three of them bent, too small to be found in
// the whole picture.
browser = await launch("finger");
page = await newPage(browser);
await page.goto(`http://localhost:${server.address().port}/?sw=off`);
await page.getByRole("button", { name: "Play with camera" }).click();
await page.getByRole("button", { name: "Turn camera off" }).waitFor();
await load({ bodyminOn: true, bodyminStill: 60, chordsOn: true });
midi = [];
await until("chord from a body with a riff from its fingers", async () => {
  midi = [...midi, ...(await take())];
  const plays = (status) => notes(midi, 0x90).filter(([s]) => s === status).length >= 3;
  return plays(0x90) && plays(0x92);
}, 120);
await shot("body-fingers");

assert.deepEqual(problems, []);
await browser.close();
server.close();
rmSync(media, { recursive: true });
console.log("The web app sends the right MIDI");
