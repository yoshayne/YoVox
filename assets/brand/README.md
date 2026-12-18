# YoVox logo files

The logo is the name as the plugin shows it in its top bar: **Yo** in the text colour, **Vox** in gold, and **VOCAL SUITE** in small spaced capitals underneath (spread to the full width of the name). The letters are vector shapes, so the logo looks the same everywhere and needs no font installed.

| File | What it is | Use it on |
|---|---|---|
| `yovox-logo.svg` | Vector master (dark letters, deep gold "Vox"; the plugin's Silver look) | Light backgrounds, print, anything that can scale |
| `yovox-logo-light.svg` | Vector, light letters and bright gold "Vox" (the plugin's Black look) | Dark backgrounds |
| `yovox-logo-transparent.png` | The master, 4000 × 1586 px, transparent background | Large uses: banners, the website, installers |
| `yovox-logo-dark.png` | Dark letters, 2000 × 793 px, transparent | Light backgrounds |
| `yovox-logo-light.png` | Light letters, 2000 × 793 px, transparent | Dark backgrounds |
| `yovox-logo-modern.svg` | **Modern variant**: the same layout and colours in the Outfit typeface (dark letters) | Light backgrounds, where a cleaner, more current look suits |
| `yovox-logo-modern-light.svg` | Modern variant, light letters and bright gold "Vox" | Dark backgrounds |
| `yovox-logo-modern-transparent.png` | Modern variant, 4000 × 1874 px, transparent background | Large uses |
| `yovox-logo-modern-dark.png` / `yovox-logo-modern-light.png` | Modern variant, 2000 × 937 px, transparent | Light / dark backgrounds |
| `yovox-icon.svg` | The icon on its own: a gold voice waveform on the plugin's black panel (rounded square, 1024 × 1024) | App/installer icon, favicon, social avatar |

Colours (the plugin's own, `source/ui/Theme.cpp`):

| | For light backgrounds | For dark backgrounds |
|---|---|---|
| Yo | `#1C1F24` | `#EEEEEE` |
| Vox | `#8A5A14` | `#D4A85A` |
| VOCAL SUITE | `#6F747C` | white at 45% |

Icon gold: `#EFD595` → `#D4A85A` → `#A8772A` (top to bottom); panel `#2A2D33` → `#111215`.

**Typeface:** DejaVu Sans Bold, turned into outlines. It is the free font closest to what the plugin shows (Lucida Grande on a Mac, Verdana on Windows). Its licence (the Bitstream Vera / DejaVu licence) is permissive and allows this. The files contain shapes, not the font.

**Modern variant typeface:** Outfit, chosen by Shayne on 2026-12-18 over Montserrat, Manrope, Poppins and Sora (Bold 700 for the name with the letters set 2% tighter, Medium 500 for VOCAL SUITE), turned into outlines. Outfit is under the SIL Open Font License 1.1; that licence covers the font itself, and artwork made with it (a logo turned into shapes) carries no licence conditions. The font is not in this repository: get `Outfit[wght].ttf` from the `ofl/outfit` folder of Google's fonts repository on GitHub (google/fonts).

The classic logo stays the main one until Shayne picks; the two are drawn from the same script and differ only in the typeface.

**Rebuild:** `tools/brand/makelogo.py` writes the three SVGs (it needs the Python packages `fonttools` and `uharfbuzz`), and `tools/brand/render.js` renders a PNG from an SVG with the browser Playwright provides:

```bash
python3 tools/brand/makelogo.py /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf assets/brand
node tools/brand/render.js assets/brand/yovox-logo.svg assets/brand/yovox-logo-transparent.png 4000
```

The modern variant (with `Outfit[wght].ttf` downloaded next to the repository):

```bash
python3 tools/brand/makelogo.py "../Outfit[wght].ttf" assets/brand --weight 700 --sub-weight 500 --word-tracking -0.02 --prefix yovox-logo-modern --no-icon
```

```bash
node tools/brand/render.js assets/brand/yovox-logo-modern.svg assets/brand/yovox-logo-modern-transparent.png 4000
```

**Before release:** the name still needs a trademark search (see the open questions in `CLAUDE.md`). A new logo doesn't change that.
