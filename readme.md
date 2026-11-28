[![Release](https://github.com/ali80/sumatrapdf/actions/workflows/release.yml/badge.svg)](https://github.com/ali80/sumatrapdf/actions/workflows/release.yml)
## SumatraPDF Reader (custom build by ali80)

This is a fork of [SumatraPDF](https://github.com/sumatrapdfreader/sumatrapdf), a multi-format (PDF, EPUB, MOBI, CBZ,
CBR, FB2, CHM, XPS, DjVu) reader for Windows under (A)GPLv3 license, with some code under BSD license (see AUTHORS).

It adds PDF editing tools for business use, with good support for Persian and other right-to-left text. Download it
from [Releases](https://github.com/ali80/sumatrapdf/releases). How to use what it adds: [user docs](docs/custom/README.md).

## How this build differs

### Telling it apart

- Teal app icon instead of yellow.
- The window title ends in "SumatraPDF (custom)", and the version has a `-custom` tag (e.g. `3.7.3-custom`).
- About shows who built it and links here.
- It uses the same settings file and install folder as official SumatraPDF, so it replaces an official install and
  keeps its settings.

### [Stamps](docs/custom/Stamps.md)

- **Image stamps**, e.g. a company seal. Add them from **Stamps ▼ → Add Stamp...** or **Manage Stamps**.
- **Text stamps** with `${date}`, `${time}`, `${user}` and `${date-fa}` (Persian calendar date) filled in when placed.
- **Locking**: a locked stamp can't be moved, resized, edited or deleted (the PDF Locked flag, which Acrobat honors).
  Any annotation can be locked from its right-click menu.
- **Manage Stamps** adds, edits, reorders and removes stamps without editing the settings file.
- One **Stamps ▼** toolbar button lists all stamps. Pick one, then click on the page to place it.

### [Persian and right-to-left text](docs/custom/Persian-and-RTL-text.md)

- The Vazirmatn font is built in and used for Persian, Arabic and Hebrew text in free text, stamps and page marks.
- Right-to-left lines are laid out right to left, including mixed text like "سلام اسم من ali هست".

### PDF editing, saved into the file

- **[Pages](docs/custom/Page-tools.md)**: rotate, crop, insert blank pages or pages from another PDF, split.
- **[Page marks](docs/custom/Page-marks.md)**: watermarks, headers and footers, page numbers and Bates numbering.
- **[Bookmarks](docs/custom/Bookmark-editing.md)**: add, rename, delete, reorder (drag and drop), indent.
- **[Measuring](docs/custom/Measuring.md)**: distance, perimeter and area with a set scale, as Acrobat-compatible measurement annotations.
- **[Batch Process](docs/custom/Batch-Process.md)**: apply a stamp, page marks, compression or OCR to many PDFs at once (also `-batch` on the command
  line). OCR needs Tesseract language files.

### Interface

- **[Dark Mode](docs/custom/Dark-mode.md)** (moon button): dark window and dark pages together, photos kept as they are.
- **[Customize Toolbar](docs/custom/Customize-toolbar.md)** (right-click the toolbar): choose and order the buttons, any command included.
- Quick highlighter, ink and free text buttons, and the current zoom, on the main toolbar.
- Flatter tabs: the selected tab gets an accent bar.

### Building and releasing

- Build with Visual Studio: `msbuild vs2022\SumatraPDF.sln -t:SumatraPDF -p:Configuration=Release -p:Platform=x64`
  (output in `out\rel64`). Upstream's `bun cmd/build.ts` also works if bun is installed.
- Pushing a `v*` tag runs [release.yml](.github/workflows/release.yml), which builds the exe and publishes it as a
  GitHub release.
- Changes from upstream are merged into `master` from time to time.

## Upstream

More information about SumatraPDF itself:
* [Website](https://www.sumatrapdfreader.org/free-pdf-reader)
* [Manual](https://www.sumatrapdfreader.org/manual)
* [Developer Information](https://www.sumatrapdfreader.org/docs/Contribute-to-SumatraPDF)
