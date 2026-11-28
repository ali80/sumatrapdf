# Batch Process

Batch Process applies one action to many PDF files at once: a stamp, a watermark, headers and footers, page numbers, Bates numbers, compression, or OCR. Open it from **Document operations → Batch Process...**.

**Available in version 3.7.1 or later.**

**Use it to stamp, number or compress a folder of PDFs in one go.** At a glance:

- **Add stamp:** places one of your [stamps](Stamps.md) on the first, last or all pages, optionally locked.
- **Add watermark / header and footer / page numbers:** use the last values of their dialogs (see [Page marks](Page-marks.md)).
- **Add Bates numbering:** numbers every page, continuing from file to file.
- **Compress / optimize:** drops unused objects, compresses streams and fonts, and downsamples images.
- **OCR (make searchable):** adds an invisible text layer to scanned pages, so you can search and copy text.

Your original files are never changed. Results go to a folder you choose, or next to each file with a suffix added to its name.

## Process many files

1. Open **Document operations → Batch Process...**, or press `Ctrl + K` and type `Batch Process` (`CmdBatchProcess`). The PDFs open in the window are already in the list.
2. Add more with **Add Files...** or **Add Folder...** (sub-folders included). Select files and click **Remove** to drop them.
3. Pick the **Action** and its options.
4. Pick where results go:
   - **Save in folder:** every result goes to one folder. Files with the same name get ` (2)`, ` (3)` added.
   - **Save next to each file, adding to its name:** `report.pdf` becomes `report_processed.pdf`.
5. Click **Run**.

The progress bar and status line show the file (and, for OCR, the page) being worked on. You can keep using SumatraPDF meanwhile. Each file shows **done** or **error** when finished. If any failed, a message lists them with the reason.

Click **Open Folder** to see the results.

## Stop a run

Click **Cancel** (or close the dialog). The file being processed finishes; files after it are skipped and marked **cancelled**. A file that fails part way leaves no output.

## Add a stamp to many files

Choose **Add stamp**, then:

- **Stamp:** one of the `Stamps` entries. Add stamps with **Add Stamp...** first.
- **Position:** one of 9 spots on the page, 0.5 inch from the edges.
- **Pages:** first page, last page, or all pages.
- **Lock stamps:** placed stamps can't be moved, resized, edited or deleted.

Text stamps fill in `${date}`, `${date-fa}`, `${time}` and `${user}` when placed, and lay out Persian and Arabic text right to left.

## Add watermarks, headers, page numbers or Bates numbers

These actions use the values you last used in **Add Watermark...**, **Add Header and Footer...**, **Add Page Numbers...** and **Add Bates Numbering...**. Set them up once in their dialog on any document, then run the batch.

For **Add Bates numbering**, set **Start at**. The first page of the first file gets that number and numbering continues through every file in the list order. The next number is saved, so the next run continues from there.

Variables like `{page}`, `{pages}`, `{file}` and `{date}` are filled in for each file.

## Make files smaller

Choose **Compress / optimize**. Unused and duplicate objects are removed and streams and fonts are compressed.

With **Downsample and re-encode images** checked, images sharper than 1.5 × **Image resolution (DPI)** are scaled down to it, and photos are re-encoded as JPEG at **JPEG quality**. An image is only replaced when the result is smaller.

Note: compressing rewrites the whole file, so digital signatures in it are no longer valid.

## Make scanned files searchable (OCR)

Choose **OCR (make searchable)** and enter the **Languages** of the text, joined with `+`, e.g. `fas+eng` for Persian and English.

OCR uses [Tesseract](https://github.com/tesseract-ocr/tesseract). It needs a language file for each language:

1. Download `<lang>.traineddata` (e.g. `eng.traineddata`, `fas.traineddata`) from [tessdata_fast](https://github.com/tesseract-ocr/tessdata_fast).
2. Put it in a `tessdata` folder next to your settings file (`%LOCALAPPDATA%\SumatraPDF\tessdata` for an installed SumatraPDF, the exe's folder for a portable one).

If a file is missing, Run tells you which one and where to put it. SumatraPDF also looks in `tessdata` next to `SumatraPDF.exe` and in the folder named by the `TESSDATA_PREFIX` environment variable.

Only pages without text are recognized; pages that already have text are left as they are. The page image is kept and the recognized text is added invisibly on top of it.

Each page is read at 300 dpi and again at 100 dpi, and the reading that finds more text is kept: small print reads best at 300 dpi, large print (e.g. Persian body text) at 100 dpi.

Tip: for better Persian results, use `fas.traineddata` from [tessdata_best](https://github.com/tesseract-ocr/tessdata_best) instead (larger and slower).

## Run from the command line

```
SumatraPDF.exe -batch <action> [-batch-out <folder>] <files or folders>
```

`<action>` is `stamp`, `watermark`, `header-footer`, `page-numbers`, `bates`, `compress` or `ocr`. Without `-batch-out`, results go next to each file with the suffix from the settings.

All other options come from the `BatchProcess` settings, which keep the dialog's last values. One line per file is printed: `ok: <file> => <result>` or `error: <file>: <reason>`. The exit code is 0 when every file worked, 1 otherwise. No window is shown.

Example: `SumatraPDF.exe -batch compress -batch-out D:\small D:\scans`

## Tips

- Use a separate output folder when the input is a folder, so results aren't picked up by the next run.
- Use **Pages: Last page** with a signature stamp to sign the end of every contract.
- Set up a watermark on one document, check it, undo it, then run it on the whole folder.
- Use `fas+eng` for Persian documents with English words or numbers.

## Settings

Under `BatchProcess` in [advanced settings](Advanced-options-settings.md):

| Setting | Default | Meaning |
| --- | --- | --- |
| `Action` | `compress` | `stamp`, `watermark`, `header-footer`, `page-numbers`, `bates`, `compress` or `ocr` |
| `Stamp` | | name of the `Stamps` entry to place |
| `StampPosition` | `bottom-right` | `top-left`, `top`, `top-right`, `left`, `center`, `right`, `bottom-left`, `bottom`, `bottom-right` |
| `StampPages` | `first` | `first`, `last` or `all` |
| `StampLocked` | `false` | lock placed stamps |
| `CompressImages` | `true` | downsample and re-encode images |
| `ImageDpi` | `150` | resolution images are downsampled to |
| `JpegQuality` | `75` | JPEG quality, 10 to 100 |
| `OcrLanguage` | `eng` | Tesseract languages, e.g. `fas+eng` |
| `UseOutputDir` | `false` | `true`: save in `OutputDir`; `false`: next to each file with `OutputSuffix` |
| `OutputDir` | | output folder |
| `OutputSuffix` | `_processed` | added to each file's name |

## See also

- [Stamps](Stamps.md): create the stamps Batch Process places.
- [Page marks](Page-marks.md): set up watermarks, headers, page numbers and Bates numbers.
- [Command-line arguments](Command-line-arguments.md): all flags, including `-batch`.
