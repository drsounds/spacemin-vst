#!/usr/bin/env node
// Takes Chromium's own list of what it is made of, with all the licenses, out of the Chromium that
// goes with the plugin: the page that chrome://credits shows. So it always fits that version.
//
//   node chromium-credits.mjs <resources.pak> <output.html>
import { readFileSync, writeFileSync } from "node:fs";
import { brotliDecompressSync, gunzipSync } from "node:zlib";

const [from, to] = process.argv.slice(2);
if (!to) {
  console.error("usage: chromium-credits.mjs <resources.pak> <output.html>");
  process.exit(1);
}
const pak = readFileSync(from);
// Version 5 of the format: a header, then a number and a place for each file, and one more place at
// the end. https://chromium.googlesource.com/chromium/src/+/main/tools/grit/grit/format/data_pack.py
if (pak.readUInt32LE(0) !== 5) throw new Error(`${from} has another format than expected`);
const count = pak.readUInt16LE(8);
const placeOf = (i) => pak.readUInt32LE(12 + i * 6 + 2);

function unpack(data) {
  if (data[0] === 0x1f && data[1] === 0x8b) return gunzipSync(data);
  // Chromium's mark for Brotli, then the size in six bytes.
  if (data[0] === 0x1e && data[1] === 0x9b) return brotliDecompressSync(data.subarray(8));
  return data;
}

for (let i = 0; i < count; i++) {
  const page = unpack(pak.subarray(placeOf(i), placeOf(i + 1)));
  if (!page.subarray(0, 4000).includes("<title>Credits</title>")) continue;
  // A list without these isn't the one.
  for (const name of ["FFmpeg", "Skia", "V8"])
    if (!page.includes(name)) throw new Error(`Chromium's credits don't mention ${name}`);
  writeFileSync(to, page);
  console.log(`Chromium's credits: ${page.length} bytes`);
  process.exit();
}
throw new Error(`${from} has no credits in it`);
