# YoVox logo files

The logo is the name as the plugin shows it in its top bar: **Yo** in the text colour, **Vox** in gold, and **VOCAL SUITE** in small spaced capitals underneath (spread to the full width of the name). The letters are vector shapes, so the logo looks the same everywhere and needs no font installed.

| File | What it is | Use it on |
|---|---|---|
| `yovox-logo.svg` | Vector master (dark letters, deep gold "Vox"; the plugin's Silver look) | Light backgrounds, print, anything that can scale |
| `yovox-logo-light.svg` | Vector, light letters and bright gold "Vox" (the plugin's Black look) | Dark backgrounds |
| `yovox-logo-transparent.png` | The master, 4000 × 1586 px, transparent background | Large uses: banners, the website, installers |
| `yovox-logo-dark.png` | Dark letters, 2000 × 793 px, transparent | Light backgrounds |
| `yovox-logo-light.png` | Light letters, 2000 × 793 px, transparent | Dark backgrounds |
| `yovox-icon.svg` | The icon on its own: a gold voice waveform on the plugin's black panel (rounded square, 1024 × 1024) | App/installer icon, favicon, social avatar |

Colours (the plugin's own, `source/ui/Theme.cpp`):

| | For light backgrounds | For dark backgrounds |
|---|---|---|
| Yo | `#1C1F24` | `#EEEEEE` |
| Vox | `#8A5A14` | `#D4A85A` |
| VOCAL SUITE | `#6F747C` | white at 45% |

Icon gold: `#EFD595` → `#D4A85A` → `#A8772A` (top to bottom); panel `#2A2D33` → `#111215`.

**Typeface:** DejaVu Sans Bold, turned into outlines. It is the free font closest to what the plugin shows (Lucida Grande on a Mac, Verdana on Windows). Its licence (the Bitstream Vera / DejaVu licence) is permissive and allows this. The files contain shapes, not the font.

**Rebuild:** `tools/brand/makelogo.py` writes the three SVGs (it needs the Python packages `fonttools` and `uharfbuzz`), and `tools/brand/render.js` renders a PNG from an SVG with the browser Playwright provides:

```bash
python3 tools/brand/makelogo.py /usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf assets/brand
node tools/brand/render.js assets/brand/yovox-logo.svg assets/brand/yovox-logo-transparent.png 4000
```

**Before release:** the name still needs a trademark search (see the open questions in `CLAUDE.md`). A new logo doesn't change that.
