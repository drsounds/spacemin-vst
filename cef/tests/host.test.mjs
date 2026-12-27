#!/usr/bin/env node
// Plays the finished plugin in the small DAW of TestHost.cpp, on Windows with a desktop.
//
//   node host.test.mjs <build folder> [folder for screenshots]
//
// Playwright's mouse plays on the page inside the plugin's window, and Chromium's own fake camera and
// microphone stand in for real ones.
import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import { mkdirSync, mkdtempSync } from "node:fs";
import { createRequire } from "node:module";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { createInterface } from "node:readline";
import { setTimeout as wait } from "node:timers/promises";

const { chromium } = createRequire(import.meta.url)("playwright");
const build = resolve(process.argv[2]);
const pictures = process.argv[3] && resolve(process.argv[3]);
if (pictures) mkdirSync(pictures, { recursive: true });
const PORT = 9333;
const env = {
  ...process.env,
  SPACEMIN_WEB_DEBUG_PORT: String(PORT),
  SPACEMIN_WEB_DATA: mkdtempSync(join(tmpdir(), "spacemin-")),
  SPACEMIN_WEB_SWITCHES:
    "use-fake-device-for-media-stream use-angle=swiftshader enable-unsafe-swiftshader",
};

/** Asks again until there is an answer. */
async function until(what, ask, seconds = 60) {
  for (const end = Date.now() + seconds * 1000; Date.now() < end; await wait(100)) {
    const answer = await ask();
    if (answer) return answer;
  }
  throw new Error(`No ${what} within ${seconds} seconds`);
}

class Host {
  midi = [];
  #waiting = [];

  constructor() {
    this.process = spawn(
      join(build, "tests/TestHost.exe"),
      [join(build, "out/SpaceminWeb.vst3")],
      { env, stdio: ["pipe", "pipe", "inherit"] },
    );
    this.ready = this.#answer("ready");
    createInterface({ input: this.process.stdout }).on("line", (line) => {
      if (line.startsWith("midi "))
        return this.midi.push(line.slice(5).split(" ").map(Number));
      console.log(`  host: ${line}`);
      if (line.startsWith("error ")) return this.#waiting.shift()?.reject(new Error(line));
      if (line === this.#waiting[0]?.line) this.#waiting.shift().resolve();
    });
    this.ended = new Promise((resolve) => this.process.once("exit", resolve));
    this.ended.then((code) => {
      for (const { line, reject } of this.#waiting)
        reject(new Error(`the host ended (${code}) before "${line}"`));
    });
  }

  #answer(line) {
    return new Promise((resolve, reject) => this.#waiting.push({ line, resolve, reject }));
  }
  tell(command) {
    const answer = this.#answer(`ok ${command.split(" ")[0]}`);
    this.process.stdin.write(`${command}\n`);
    return answer;
  }
  take() {
    return this.midi.splice(0);
  }
}

const of = (midi, kind) => midi.filter(([, status]) => (status & 0xf0) === kind);
/** The notes that began and never ended. */
function hanging(midi) {
  const on = new Set();
  for (const [port, status, note] of midi) {
    if ((status & 0xf0) === 0x90) on.add(`${port}:${status & 15}:${note}`);
    if ((status & 0xf0) === 0x80) on.delete(`${port}:${status & 15}:${note}`);
  }
  return [...on];
}

const running = () =>
  execFileSync("tasklist", ["/fi", "imagename eq SpaceminWebView.exe", "/fo", "csv", "/nh"], {
    encoding: "utf8",
  }).includes("SpaceminWebView");

/** The whole screen, as someone in front of it sees it. */
function screen(name) {
  if (!pictures) return;
  const file = join(pictures, `${name}.png`);
  execFileSync("powershell", [
    "-NoProfile",
    "-Command",
    `Add-Type -AssemblyName System.Windows.Forms, System.Drawing
     $area = [System.Windows.Forms.SystemInformation]::VirtualScreen
     $picture = New-Object System.Drawing.Bitmap $area.Width, $area.Height
     [System.Drawing.Graphics]::FromImage($picture).CopyFromScreen($area.Location, [System.Drawing.Point]::Empty, $area.Size)
     $picture.Save('${file}')`,
  ]);
}

const step = (text) => console.log(text);
let browser;
const pages = () => browser.contexts().flatMap((context) => context.pages());
const settingsOf = (page) =>
  page.evaluate(() => JSON.parse(localStorage.getItem("thereminen:settings:v1") ?? "{}"));

async function play(page, milliseconds) {
  await page.mouse.move(680, 400);
  await page.mouse.down();
  await page.mouse.move(600, 380, { steps: 20 });
  await wait(milliseconds);
}

/** What went wrong in the pages. */
const problems = [];

async function test() {
  step("The window opens with the web app in it");
  const host = new Host();
  await host.ready;
  await host.tell("open");
  browser = await until("web view", () =>
    chromium.connectOverCDP(`http://127.0.0.1:${PORT}`).catch(() => null),
  );
  const page = await until("page", () => pages().find((p) => p.url().includes("spacemin")));
  page.on("pageerror", (e) => problems.push(String(e)));
  page.on("console", (m) => m.type() === "error" && problems.push(m.text()));
  await page.getByRole("button", { name: "Play by touch" }).waitFor();
  const inner = () => page.evaluate(() => `${innerWidth}x${innerHeight}`);
  await until("page as large as the window", async () => (await inner()) === "960x640", 10);
  screen("1-start");

  step("It follows the window's size");
  await host.tell("resize 1000 700");
  await until("larger page", async () => (await inner()) === "1000x700", 10);
  await host.tell("resize 960 640");
  await until("smaller page", async () => (await inner()) === "960x640", 10);

  step("Dragging the mouse plays notes in the DAW");
  await page.getByRole("button", { name: "Play by touch" }).click();
  await page.getByTestId("note").waitFor();
  host.take();
  await play(page, 300);
  screen("2-playing");
  await page.mouse.up();
  await wait(600);
  let midi = host.take();
  assert(of(midi, 0x90).length > 1, "several notes");
  assert(
    of(midi, 0x90).every(([port, status]) => port === 1 && status === 0x91),
    "on the right hand's output",
  );
  assert.deepEqual(hanging(midi), [], "all of them end");

  step("The page hears the DAW's tempo");
  await host.tell("play");
  await page.getByRole("button", { name: "Settings", exact: true }).click();
  await page.getByText("Channels, pitch bend", { exact: false }).click();
  await page.getByText("Host tempo: 120 BPM").waitFor({ timeout: 10_000 });
  await page.getByRole("button", { name: "Close settings" }).first().click();

  step("Chords keep the DAW's beat");
  const chordsOn = { ...(await settingsOf(page)), chordsOn: true, midiChordChannel: 5 };
  // As when a project is loaded: what the plugin saves comes back as it was.
  await page.evaluate(
    (settings) => localStorage.setItem("thereminen:settings:v1", JSON.stringify(settings)),
    chordsOn,
  );
  await wait(300);
  await host.tell("save");
  await page.evaluate(() => localStorage.setItem("thereminen:settings:v1", "{}"));
  await wait(300);
  await host.tell("load");
  await until("settings from the project", async () => (await settingsOf(page)).chordsOn, 10);
  await wait(500);
  host.take();
  for (let i = 0; i < 3; i++) {
    await play(page, 900);
    if (i === 0) screen("3-chords");
    await page.mouse.up();
    await wait(1200);
  }
  midi = host.take();
  const chords = midi.filter(([port, status]) => port === 1 && status === 0x94);
  console.log("  notes on channel 5:", chords.map(([, , note, , at]) => `${note} at ${at}`).join(", "));
  assert(chords.length >= 9, "three chords on channel 5");
  // A computer without a graphics card draws the page so slowly that notes can miss their beat by
  // a frame or two. They are never early.
  for (const [, , , , at] of chords)
    assert(at - Math.floor(at + 0.0001) < 0.3, `on a beat, or just after it, not at ${at}`);
  assert.deepEqual(hanging(midi), []);

  step("The left hand has an output of its own");
  await page.mouse.move(150, 400);
  await page.mouse.down();
  await wait(2500);
  await page.mouse.up();
  await wait(1500);
  midi = host.take();
  const melody = of(midi, 0x90).filter(([port]) => port === 0);
  console.log("  melody:", melody.map(([, , note, , at]) => `${note} at ${at}`).join(", "));
  assert(melody.length >= 2, "a melody");
  assert(melody.every(([, status]) => status === 0x90), "on channel 1");
  assert(midi.some(([port, status, a]) => port === 0 && status === 0xb0 && a === 11));
  assert.deepEqual(hanging(midi), []);

  step("Both share the first output if the DAW doesn't turn on the second");
  await host.tell("one-output");
  host.take();
  await play(page, 900);
  await page.mouse.up();
  await wait(1200);
  midi = host.take();
  assert(of(midi, 0x90).length > 0, "notes");
  assert(midi.every(([port]) => port === 0), "all on the first output");
  await host.tell("two-outputs");

  step("It plays on with the window closed");
  await page.mouse.move(680, 400);
  await page.mouse.down();
  await host.tell("close");
  await wait(500);
  host.take();
  await page.mouse.move(560, 400, { steps: 10 });
  await wait(1000);
  assert(of(host.take(), 0x90).length > 0, "notes without a window");
  await host.tell("open");
  await until("page in the window", async () => (await inner()) === "960x640", 10);
  await page.mouse.up();
  await wait(1000);
  screen("4-open-again");

  step("A second plugin has a page of its own in the same program");
  const other = new Host();
  await other.ready;
  await other.tell("open");
  const second = await until("second page", () => pages().find((p) => p !== page));
  await second.getByRole("button", { name: "Play by touch" }).waitFor();
  assert.equal((await settingsOf(second)).chordsOn ?? false, false, "with settings of its own");
  host.take();
  other.take();
  await second.getByRole("button", { name: "Play by touch" }).click();
  await second.getByTestId("note").waitFor();
  await play(second, 300);
  await second.mouse.up();
  await wait(600);
  assert(of(other.take(), 0x90).length > 0, "the second one plays");
  assert.equal(of(host.take(), 0x90).length, 0, "and the first one doesn't");

  step("The camera starts and the hand model loads");
  await second.reload();
  const start = second.getByRole("button", { name: "Play with camera" });
  await start.waitFor();
  await start.click();
  await second.getByRole("button", { name: "Turn camera off" }).waitFor();
  await until("hand model", () =>
    second.evaluate(() =>
      performance
        .getEntriesByType("resource")
        .some((r) => r.name.endsWith("/hand_landmarker.task") && r.responseEnd > 0),
    ),
  );
  await second.getByText("Hold both hands up to the camera").waitFor();
  await wait(1500);
  screen("5-camera");

  step("The body model loads, and the microphone listens");
  await second.evaluate(() =>
    localStorage.setItem(
      "thereminen:settings:v1",
      JSON.stringify({ chordsOn: true, humOn: true, bodyminOn: true }),
    ),
  );
  await wait(300);
  await second.reload();
  await start.waitFor();
  await start.click();
  // PROBE, to be taken out again: why does the body model sometimes never load?
  second.on("console", (m) => console.log("  page:", m.type(), m.text().slice(0, 300)));
  second.on("pageerror", (e) => console.log("  page error:", String(e).slice(0, 300)));
  second.on("requestfailed", (r) => console.log("  failed:", r.url(), r.failure()?.errorText));
  const cdp = await second.context().newCDPSession(second);
  for (let round = 1; round <= 6; round++) {
    if (round > 1) {
      await second.reload();
      await start.waitFor();
      await start.click();
    }
    const began = Date.now();
    await second.evaluate(() => {
      window.probeFrames = 0;
      const count = () => (window.probeFrames++, requestAnimationFrame(count));
      count();
    });
    let done = false;
    for (let i = 0; i < 9 && !done; i++) {
      const asked = Date.now();
      const s = await second.evaluate(() => ({
        frames: window.probeFrames,
        visible: document.visibilityState,
        now: Math.round(performance.now()),
        body: document.querySelector("[data-testid=bodymin]")?.textContent,
        text: document.body.innerText.replace(/\s+/g, " ").slice(0, 120),
        files: performance
          .getEntriesByType("resource")
          .filter((r) => /mediapipe|models|vision/.test(r.name))
          .map((r) => `${r.name.split("/").pop()} ${Math.round(r.startTime)}-${Math.round(r.responseEnd)}`),
      }));
      console.log(`  round ${round}, ${Date.now() - began} ms (answer took ${Date.now() - asked}):`, JSON.stringify(s));
      done = !!s.body && !/Loading/.test(s.body);
      if (!done && i === 7) {
        await cdp.send("Profiler.enable");
        await cdp.send("Profiler.start");
        await wait(5000);
        const { profile } = await cdp.send("Profiler.stop");
        const hits = new Map();
        const top = new Map();
        profile.nodes.forEach((n) => {
          const c = n.callFrame;
          const name = `${c.functionName || "?"} ${c.url.split("/").pop()}:${c.lineNumber}:${c.columnNumber}`;
          hits.set(name, (hits.get(name) ?? 0) + (n.hitCount ?? 0));
        });
        [...hits].sort((a, b) => b[1] - a[1]).slice(0, 15).forEach(([k, v]) => top.set(k, v));
        console.log("  profile:", JSON.stringify([...top]));
      }
      if (!done) await wait(10_000);
    }
    console.log(`  round ${round}: ${done ? "loaded" : "STUCK"}`);
    if (!done) screen(`stuck-${round}`);
  }
  // Without a graphics card this has taken more than a minute.
  await second.getByTestId("bodymin").filter({ hasText: "Nobody in the picture" }).waitFor({
    timeout: 180_000,
  });
  // A note, or the question for one.
  await second.getByTestId("hum").filter({ hasText: /^([A-G]♯?\d|Hum…)$/ }).waitFor();
  await second.getByRole("button", { name: "Hum a phrase" }).waitFor();
  screen("6-body-and-voice");

  step("Everything ends with the DAW");
  await other.tell("quit");
  assert.equal(await other.ended, 0);
  await until("one page less", () => pages().length === 1, 15);
  // Not asked to: like a DAW that crashes.
  host.process.kill();
  await until("end of the web view", () => !running(), 30);
  assert.deepEqual(problems, []);
}

let ended = false;
try {
  await Promise.race([
    test(),
    wait(1_200_000, undefined, { ref: false }).then(() => {
      throw new Error("The test takes too long");
    }),
  ]);
  ended = true;
  console.log("The plugin plays in a DAW");
} catch (e) {
  console.error(e);
  console.error("In the pages:", problems);
  screen("failed");
  for (const page of browser ? pages() : [])
    console.error(
      await page
        .evaluate(async () => ({
          url: location.href,
          // What the web view has from the plugin, and what the page has.
          given: await (await fetch("/plugin/state.js")).text(),
          own: window.spaceminState,
          text: document.body.innerText.slice(0, 1000),
        }))
        .catch(String),
    );
}
process.exit(ended ? 0 : 1);
