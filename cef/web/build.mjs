#!/usr/bin/env node
// Builds the web app for the plugin: Thereminen at the commit in thereminen.ref, plus overlay/
// (the midi-out app) and texts/, minus everything that makes sound.
//
//   node cef/web/build.mjs <output folder> [--source <a Thereminen checkout>] [--check]
//
// --check also runs the web app's own checks and tests, ours among them. Needs git, Node and Bun.
import { execFileSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const REPOSITORY = "https://github.com/drsounds/thereminen";
/** Sound and what only matters on the web. The DAW records, so the recorder goes too. */
const LEFT_OUT = [
  "tone",
  "grains",
  "samples",
  "equalizer",
  "impulse-response",
  "reverb",
  "recorder",
  "live-update",
];

const here = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const check = take("--check", false);
const from = take("--source", true) ?? REPOSITORY;
if (args.length !== 1) {
  console.error("usage: build.mjs <output folder> [--source <checkout>] [--check]");
  process.exit(1);
}
const output = resolve(args[0]);
const work = `${output}.work`;
const commit = readFileSync(join(here, "thereminen.ref"), "utf8").trim();

function take(name, hasValue) {
  const i = args.indexOf(name);
  if (i < 0) return undefined;
  return hasValue ? args.splice(i, 2)[1] : args.splice(i, 1).length > 0;
}

const run = (command, ...rest) =>
  execFileSync(command, rest, {
    cwd: work,
    stdio: "inherit",
    env: {
      ...process.env,
      VITE_APPS_DISABLED: LEFT_OUT.join(","),
      VITE_COMMIT_HASH: commit,
    },
  });

/** Texts of ours are added to the app's, or replace them. */
function merge(into, add) {
  for (const [key, value] of Object.entries(add)) {
    if (typeof value === "string") into[key] = value;
    else merge((into[key] ??= {}), value);
  }
}

if (!existsSync(join(work, ".git"))) {
  mkdirSync(work, { recursive: true });
  run("git", "init", "-q");
}
run("git", "fetch", "-q", "--depth", "1", from, commit);
run("git", "checkout", "-q", "-f", commit);
run("git", "clean", "-qfd");
cpSync(join(here, "overlay"), work, { recursive: true });
for (const language of ["en", "sv"]) {
  const file = join(work, `src/locales/${language}.json`);
  const texts = JSON.parse(readFileSync(file, "utf8"));
  merge(texts, JSON.parse(readFileSync(join(here, `texts/${language}.json`), "utf8")));
  writeFileSync(file, `${JSON.stringify(texts, null, 2)}\n`);
}
run("bun", "install", "--frozen-lockfile");
if (check) {
  run("bun", "run", "typecheck");
  run("bun", "x", "eslint", "src/apps/midi-out");
  run("bun", "run", "test");
}
run("bun", "run", "build:native-update");

rmSync(output, { recursive: true, force: true });
cpSync(join(work, "native-bundle"), output, { recursive: true });
// For the browser and the Android app only.
for (const file of [
  ".well-known",
  "capacitor-live-update.json",
  "manifest.webmanifest",
  "robots.txt",
  "sw.js",
])
  rmSync(join(output, file), { recursive: true, force: true });
cpSync(join(here, "plugin"), join(output, "plugin"), { recursive: true });
const page = join(output, "index.html");
const html = readFileSync(page, "utf8");
if (!html.includes("<head>")) throw new Error("index.html has no <head> to put the bridge in");
writeFileSync(
  page,
  html.replace(
    "<head>",
    '<head><script src="/plugin/state.js"></script><script src="/plugin/bridge.js"></script>',
  ),
);
console.log(`The web app is in ${output}`);
