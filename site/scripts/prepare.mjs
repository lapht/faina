// SPDX-License-Identifier: GPL-3.0-or-later
// Runs before every build: turns the repository's own files into what Astro reads.
// Nothing here is committed (see site/.gitignore); edit the sources instead.
//
// - content/lessons/<locale>/*.md (the app's lessons) -> src/content/docs/[it/]lessons/
//   with a title taken from the first heading. The lesson files are not modified.
// - tools/check_i18n.py --json -> src/data/completion.json (translation status)
// - the newest stable GitHub release (else the newest pre-release) and its SHA256SUMS,
//   plus a newer pre-release, if any, as a preview
//   -> src/data/release.json, fetched at build time: visitors' browsers never call
//   GitHub. The deploy workflow rebuilds the site whenever a release is published.
// - brand/ fonts, logo, mascot and icon files -> public/brand/ (copied byte for byte)
import { execFileSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const site = join(dirname(fileURLToPath(import.meta.url)), "..");
const repo = join(site, "..");
const REPO_SLUG = "lapht/faina";

// Site locale -> folder under content/lessons. English is the root locale.
const LOCALES = { root: "en-US", it: "it" };

// Added on the site only (the app has no CLI): where faina-cli comes from.
const CLI_NOTE = {
  root: ":::note\nThe `faina-cli` commands in this lesson run on a computer. The tool is not packaged yet: [build it from source](/faina/contribute/#build-from-source).\n:::",
  it: ":::note\nI comandi `faina-cli` di questa lezione si usano su un computer. Lo strumento non è ancora distribuito già pronto: [si compila dai sorgenti](/faina/it/contribute/#compilare-dai-sorgenti).\n:::",
};

function lessonOrder() {
  const src = readFileSync(join(repo, "app/logic/src/lesson.cpp"), "utf8");
  const m = src.match(/lessonOrder\(\)\s*\{[\s\S]*?order\s*=\s*\{([\s\S]*?)\};/);
  if (!m) throw new Error("lesson order not found in app/logic/src/lesson.cpp");
  return [...m[1].matchAll(/"([a-z0-9-]+)"/g)].map((x) => x[1]);
}

function yamlString(s) {
  return JSON.stringify(s); // JSON strings are valid YAML scalars
}

function lessons() {
  const order = lessonOrder();
  for (const [siteLocale, folder] of Object.entries(LOCALES)) {
    const out = join(site, "src/content/docs", siteLocale === "root" ? "" : siteLocale, "lessons");
    rmSync(out, { recursive: true, force: true });
    mkdirSync(out, { recursive: true });
    const dir = join(repo, "content/lessons", folder);
    for (const name of readdirSync(dir).filter((n) => n.endsWith(".md"))) {
      const id = name.slice(0, -3);
      const text = readFileSync(join(dir, name), "utf8");
      const lines = text.split("\n");
      const first = lines.findIndex((l) => l.startsWith("# "));
      if (first < 0) throw new Error(`${folder}/${name}: no "# " heading`);
      const title = lines[first].slice(2).trim();
      const body = lines.slice(first + 1).join("\n").trimStart();
      const order_ = order.indexOf(id);
      const usesCli = body.includes("faina-cli");
      const fm = [
        "---",
        `title: ${yamlString(title)}`,
        `sidebar:`,
        `  order: ${order_ < 0 ? 99 : order_ + 1}`,
        `lessonId: ${yamlString(id)}`,
        `usesCli: ${usesCli}`,
        `editUrl: ${yamlString(`https://github.com/${REPO_SLUG}/edit/main/content/lessons/${folder}/${name}`)}`,
        "---",
        "",
      ].join("\n");
      const note = usesCli ? CLI_NOTE[siteLocale] + "\n\n" : "";
      writeFileSync(join(out, name), fm + note + body);
    }
  }
}

function completion() {
  const out = join(site, "src/data/completion.json");
  mkdirSync(dirname(out), { recursive: true });
  execFileSync("python3", [join(repo, "tools/check_i18n.py"), "--root", repo, "--json", out], { stdio: "ignore" });
}

async function release() {
  const out = join(site, "src/data/release.json");
  mkdirSync(dirname(out), { recursive: true });
  const headers = { Accept: "application/vnd.github+json", "User-Agent": "faina-site-build" };
  if (process.env.GITHUB_TOKEN) headers.Authorization = `Bearer ${process.env.GITHUB_TOKEN}`;
  try {
    const res = await fetch(`https://api.github.com/repos/${REPO_SLUG}/releases?per_page=20`, { headers });
    if (!res.ok) throw new Error(`GitHub API ${res.status}`);
    // Only app releases (v1.2.3, v1.2.3-alpha.1): separate test builds such as the USB
    // spike (#16, tag usb-spike-*) are never offered on the download page.
    const list = (await res.json()).filter((r) => !r.draft && /^v\d/.test(r.tag_name));
    if (!list.length) throw new Error("no release");
    // The stable release is the one to download; a newer pre-release is linked as a
    // preview for testers. Without a stable release, the newest pre-release is shown.
    const stable = list.find((x) => !x.prerelease) ?? null;
    const r = stable ?? list[0];
    const newer = list[0] !== r ? list[0] : null;
    const sumsAsset = r.assets.find((a) => a.name === "SHA256SUMS");
    let sums = {};
    if (sumsAsset) {
      const s = await fetch(sumsAsset.browser_download_url, { headers: { "User-Agent": "faina-site-build" } });
      if (!s.ok) throw new Error(`SHA256SUMS ${s.status}`);
      for (const line of (await s.text()).split("\n")) {
        const m = line.match(/^([0-9a-f]{64})\s+\*?(.+)$/);
        if (m) sums[m[2].trim()] = m[1];
      }
    }
    const data = {
      tag: r.tag_name,
      name: r.name || r.tag_name,
      url: r.html_url,
      prerelease: r.prerelease,
      published: r.published_at,
      hasStable: Boolean(stable),
      preview: newer ? { tag: newer.tag_name, name: newer.name || newer.tag_name, url: newer.html_url, published: newer.published_at } : null,
      assets: r.assets.map((a) => ({ name: a.name, url: a.browser_download_url, size: a.size, sha256: sums[a.name] ?? null })),
    };
    writeFileSync(out, JSON.stringify(data, null, 2) + "\n");
    console.log(`release: ${data.tag}${data.prerelease ? " (pre-release)" : ""}`);
  } catch (e) {
    if (process.env.FAINA_SITE_REQUIRE_RELEASE === "1") throw e;
    console.warn(`release: not available (${e.message}); the download page links to the releases list`);
    writeFileSync(out, JSON.stringify({ tag: null }, null, 2) + "\n");
  }
}

function brand() {
  const out = join(site, "public/brand");
  rmSync(out, { recursive: true, force: true });
  const copy = (from, to = from) => {
    mkdirSync(dirname(join(out, to)), { recursive: true });
    cpSync(join(repo, "brand", from), join(out, to), { recursive: true });
  };
  for (const f of readdirSync(join(repo, "brand/fonts"))) copy(`fonts/${f}`);
  for (const f of ["mark.svg", "lockup.svg", "favicon-16.svg", "favicon-32.png", "icon-256.jpg"]) copy(`logo/${f}`);
  copy("mascot/png");
  copy("icons/svg");
  copy("scenes/rooftops-wide.png");
  copy("social/social-preview.png");
  copy("LICENSE");
}

lessons();
completion();
brand();
await release();
if (!existsSync(join(site, "src/data/release.json"))) process.exit(1);
