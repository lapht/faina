// SPDX-License-Identifier: GPL-3.0-or-later
// Accessibility check of the built site: axe-core (WCAG 2.1 A and AA, which includes
// colour contrast) on every page, at phone and desktop width, plus: no horizontal
// scrolling and no request to another host (no trackers, fonts or scripts from third
// parties).
import { readdirSync, statSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright";
import { serve } from "./serve.mjs";

const require = createRequire(import.meta.url);
const axeSource = require("fs").readFileSync(require.resolve("axe-core/axe.min.js"), "utf8");
const dist = join(dirname(fileURLToPath(import.meta.url)), "..", "dist");

function pages(dir) {
  return readdirSync(dir).flatMap((n) => {
    const p = join(dir, n);
    if (statSync(p).isDirectory()) return pages(p);
    return n === "index.html" ? ["/faina/" + relative(dist, dirname(p)).split("\\").join("/") + "/"] : [];
  }).map((u) => u.replace(/\/+/g, "/"));
}

const { url, close } = await serve(dist);
const browser = await chromium.launch(process.env.CHROMIUM_PATH ? { executablePath: process.env.CHROMIUM_PATH } : {});
let failures = 0;
const list = pages(dist);
for (const [width, height] of [[390, 844], [1280, 800]]) {
  const page = await browser.newPage({ viewport: { width, height } });
  const foreign = new Set();
  page.on("request", (r) => { if (!r.url().startsWith(url) && !r.url().startsWith("data:")) foreign.add(r.url()); });
  for (const path of list) {
    await page.goto(url + path, { waitUntil: "networkidle" });
    await page.addScriptTag({ content: axeSource });
    const result = await page.evaluate(async () =>
      // eslint-disable-next-line no-undef
      await axe.run(document, { runOnly: { type: "tag", values: ["wcag2a", "wcag2aa", "wcag21a", "wcag21aa"] } }));
    for (const v of result.violations) {
      failures++;
      console.log(`${path} @${width}px: ${v.id} (${v.impact}): ${v.help}`);
      for (const n of v.nodes.slice(0, 3)) console.log(`    ${n.target.join(" ")}`);
    }
    const overflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth);
    if (overflow > 0) { failures++; console.log(`${path} @${width}px: scrolls horizontally by ${overflow}px`); }
  }
  for (const f of foreign) { failures++; console.log(`request to another host: ${f}`); }
  await page.close();
}
await browser.close();
close();
console.log(`${list.length} pages, 2 widths, ${failures} problems`);
process.exit(failures ? 1 : 0);
