// SPDX-License-Identifier: GPL-3.0-or-later
// Serves dist/ under /faina/ like GitHub Pages, for the checks. Returns { url, close }.
import { createReadStream, existsSync, statSync } from "node:fs";
import { createServer } from "node:http";
import { extname, join, normalize } from "node:path";

const TYPES = { ".html": "text/html; charset=utf-8", ".css": "text/css", ".js": "text/javascript", ".svg": "image/svg+xml",
  ".png": "image/png", ".jpg": "image/jpeg", ".ttf": "font/ttf", ".json": "application/json", ".woff2": "font/woff2",
  ".wasm": "application/wasm", ".pf_meta": "application/octet-stream", ".pf_index": "application/octet-stream", ".pf_fragment": "application/octet-stream" };

export function serve(dist, port = 0) {
  return new Promise((resolve) => {
    const server = createServer((req, res) => {
      const url = decodeURIComponent(new URL(req.url, "http://x").pathname);
      if (!url.startsWith("/faina/")) { res.writeHead(404); return res.end(); }
      let p = normalize(join(dist, url.slice("/faina/".length)));
      if (!p.startsWith(dist)) { res.writeHead(403); return res.end(); }
      if (existsSync(p) && statSync(p).isDirectory()) p = join(p, "index.html");
      if (!existsSync(p)) { res.writeHead(404); return res.end(); }
      res.writeHead(200, { "Content-Type": TYPES[extname(p)] ?? "application/octet-stream" });
      createReadStream(p).pipe(res);
    });
    server.listen(port, "127.0.0.1", () => resolve({ url: `http://127.0.0.1:${server.address().port}`, close: () => server.close() }));
  });
}
