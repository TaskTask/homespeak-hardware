// Copyright (c) 2026 TaskTask LLC
// SPDX-License-Identifier: MIT
// The browser build drawing tools/render/pages.txt headless in Node, for tools/render/snapshots.py --web:
// the same pages through the same directives as the desktop render program, so the snapshots check that
// the build the editor uses draws what the firmware draws.
//
//   node tools/web/render.mjs <board> <messages.txt> <output dir>
import { readFileSync, writeFileSync } from "node:fs";
import { basename, join } from "node:path";
import { createScreen } from "./dist/nightstand-ui.js";

const [board, file, outDir] = process.argv.slice(2);
if (!board || !file || !outDir) {
  console.error("usage: node tools/web/render.mjs <board> <messages.txt> <output dir>");
  process.exit(2);
}
const screen = await createScreen(board);

function savePpm(path) {
  const rgba = screen.pixels();
  const rgb = Buffer.alloc(screen.width * screen.height * 3);
  for (let i = 0, j = 0; i < rgba.length; i += 4) {
    rgb[j++] = rgba[i];
    rgb[j++] = rgba[i + 1];
    rgb[j++] = rgba[i + 2];
  }
  writeFileSync(path, Buffer.concat([Buffer.from(`P6\n${screen.width} ${screen.height}\n255\n`), rgb]));
}

const layout = { density: "comfortable", home: "classic" };

function run(path, depth) {
  for (let line of readFileSync(path, "utf8").split("\n")) {
    line = line.replace(/\r$/, "");
    if (!line || line.startsWith("#")) continue;
    if (line.startsWith("@include ")) {
      if (depth > 8) throw new Error(`${path}: includes nest too deep`);
      run(line.slice(9), depth + 1);
    } else if (line === "@reset") {
      layout.density = "comfortable";
      layout.home = "classic";
      screen.reset().advance(5);
    } else if (line.startsWith("@open ")) {
      const [page, entity] = line.slice(6).split(" ");
      screen.openDetail(page, entity).advance(5);
    } else if (line.startsWith("@density ") || line.startsWith("@home ")) {
      if (line.startsWith("@density ")) layout.density = line.slice(9).trim();
      else layout.home = line.slice(6).trim();
      screen.setLayout(layout).advance(5);
    } else if (line.startsWith("@image ")) {
      if (!screen.image(readFileSync(line.slice(7)))) throw new Error(`${line}: not drawn`);
      screen.advance(5);
    } else if (line.startsWith("@shot ")) {
      screen.advance(150);
      const out = join(outDir, basename(line.slice(6)));
      savePpm(out);
      console.log(`saved ${out}`);
      for (const problem of screen.lint()) console.log(`lint: ${out}: ${problem}`);
    } else {
      screen.feed(line).advance(5);
    }
  }
}

run(file, 0);
for (const ev of screen.events()) console.log(`event: ${ev}`);
