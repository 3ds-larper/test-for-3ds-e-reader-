# MangaReader 3DS (v1)

A manga/comic reader for the Nintendo 3DS, inspired by NOBORU on PS Vita. Original code (nothing copied
from NOBORU). Reads **.cbz / .zip** files and **folders of images** (JPG, PNG, BMP) from your SD card.

## Get the .cia (no software to install)
1. Make a free GitHub account, create a new repository, and upload everything in this folder
   (including the hidden `.github` folder).
2. Open the repo's **Actions** tab, then **Build CIA**, and wait a few minutes for it to finish.
   (If it didn't start, click **Run workflow**.)
3. Open the finished run and download the **MangaReader3DS** artifact. It contains the `.cia`
   and a `.3dsx` (for the Homebrew Launcher).
4. Copy the `.cia` to your SD card and install it with **FBI** (needs custom firmware).

Building locally instead: install devkitARM + libctru (devkitPro), put `makerom` and `bannertool`
on your PATH, then run `make all cia`.

## Using it
Put manga on the SD card, for example `sd:/manga/One Piece v01.cbz`. The app starts in `/manga`.

| In the list | |
|---|---|
| D-pad / circle pad | move (L/R jump a page) |
| A / touch a selected row | open |
| B | go up a folder |
| Y | continue the last book |
| X | settings |
| START | exit |

| In the reader | |
|---|---|
| Circle pad / D-pad | scroll (press down at the bottom = next page) |
| L / R | turn page (swapped in right-to-left mode) |
| A / B | next / previous page |
| X / Y | zoom in / out |
| SELECT | switch dual-screen / top-only |
| Touch drag | pan; tap left/right third to turn page |
| START | back to the list |

**Dual-screen mode** treats both screens as one tall display, so a normal 2:3 manga page fits
exactly at 100% zoom. Reading position is saved per book. Settings and progress live in
`sd:/3ds/MangaReader3DS/`.

## Known limits (v1)
- Pages take a few seconds to load on an Old 3DS (software JPEG decoding). Smaller page images load faster.
- Very large page images are refused (about 5 megapixels on Old 3DS, more on New 3DS). Resize to ~1600px tall.
- No WebP, no password-protected or Zip64 archives, no RAR/CBR. Pages with Japanese file names are fine
  to read, but the list shows `?` for non-ASCII characters.
- No online sources / downloading yet (NOBORU's catalog feature). Planned next.

## Developer notes
- `tools/run_host_test.sh <testdata>` builds the reader/browser code for your PC and runs it against a fake
  3DS framebuffer (see `tools/host_test.c`).
- Image decoding: `stb_image` (public domain). Rendering is plain software into the 3DS framebuffer.
