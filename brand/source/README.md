# Brand sources

These scripts rebuild every file in `brand/` from code: pixel art, icons, logos, scenes,
tokens, the screen mock-ups and the social preview. They are GPL-3.0-or-later, like the
rest of the code; the files they produce are CC BY-SA 4.0 (see `../LICENSE`).

## Requirements

- Python 3.10 or newer with `requirements.txt` (numpy, Pillow).
- Node.js 18 or newer with `package.json` (Playwright) and its Chromium, for the screens,
  the social preview and the `.nro` icon, which are rendered in a browser.

Tested with Python 3.14, Node 26, numpy 2.5.5, Pillow 13.0.0 and Playwright 1.66.1.

## Rebuild into a temporary folder

Run it from a copy, so nothing is installed in the repository:

```sh
cp -r brand /tmp/faina-brand && cd /tmp/faina-brand/source
python3 -m venv .venv && . .venv/bin/activate && pip install -r requirements.txt
npm install && npx playwright install chromium
./all.sh /tmp/faina-brand-out          # an empty folder, never brand/ itself
python3 compare.py /tmp/faina-brand-out
```

`all.sh` refuses to write into `brand/` or into a folder it did not create, because the
first step wipes the output folder. The approved files are never regenerated in place:
if a change is wanted, review the rebuilt files and copy them over in a pull request.

## What reproduces

Checked on 2026-12-22 with the versions above: `compare.py` finds all 162 files identical.
Raster images match pixel for pixel (PNG compression may differ between Pillow versions,
so bytes can change). SVG files match once the Content Credentials (C2PA) manifest in the
approved files is ignored: a rebuild does not add one. The comparison only reads the
approved files; the manifests stay in them.

`mascot.py` and `body.py` can also be run on their own: they write a preview sheet
(`faces.png`, `body.png`) into the current folder.

## Files

| File | Builds |
|---|---|
| `px.py` | palette and pixel tools shared by the others |
| `mascot.py`, `body.py` | portrait sprites and side views |
| `icons.py` | 16x16 icons |
| `logo.py`, `logo16.py` | vector mark, wordmark, 16 px favicon |
| `scene.py` | night rooftop backgrounds |
| `build.py` | everything above, atlases, GIFs and tokens |
| `screens.html`, `screens.py` | screen mock-ups (sample data) |
| `social.py` | social preview and the source of the `.nro` icon |
| `shot.js` | renders HTML with Playwright |
| `out.py` | output folder checks |
| `all.sh` | runs the whole chain |
| `compare.py` | compares a rebuild with the approved files |
