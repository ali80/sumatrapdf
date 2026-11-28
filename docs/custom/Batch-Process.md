# Batch Process

Batch Process applies one action to many PDF files at once: a stamp, a watermark, a header and footer, page numbers, Bates numbers, compression or OCR. Open it from the right-click menu under **Document → Batch Process...**, or from the command line with `-batch`.

**Available in the custom build (ali80) 3.7.2 or later.**

**Use it to stamp, number, compress or OCR a folder of PDFs in one go.**

- **Add stamp:** places one of your [stamps](Stamps.md) on the first, last or all pages, optionally locked.
- **Add watermark / header and footer / page numbers:** uses the last values of their dialogs (see [Page marks](Page-marks.md)).
- **Add Bates numbering:** numbers every page, continuing from file to file.
- **Compress / optimize:** removes unused objects, compresses streams and fonts, and downsamples images.
- **OCR (make searchable):** adds an invisible text layer to scanned pages, so you can search and copy their text.
- **Command line:** `-batch <action>` runs the same actions without a window.

Your original files are never written to. Results go to a folder you choose, or next to each file with a suffix added to its name.

## Process many files

1. Open Batch Process:
   - Right-click the page, then **Document → Batch Process...**.
   - Press `Ctrl + K`, then `Batch Process` or `Compress / OCR / Stamp Many PDFs` (`CmdBatchProcess`). This works with no document open too.
2. The PDFs open in the window are already in the list. Add more with **Add Files...** or **Add Folder...** (sub-folders included). Select files and click **Remove** to drop them.
3. Pick the **Action** and its options.
4. Pick where results go:
   - **Save in folder:** every result goes to that folder, created if needed. **Browse...** picks it.
   - **Save next to each file, adding to its name:** with the default `_processed`, `report.pdf` becomes `report_processed.pdf`. The suffix can't be empty.
5. Click **Run**.

The progress bar and status line show the file being worked on, and for OCR the page. You can keep using SumatraPDF meanwhile. Each file is marked **done** or **error** as it finishes, and the status line ends with "Done: N succeeded, M failed". If any failed, a message lists them with the reason.

Click **Open Folder** to see the results.

Note: results never overwrite an input file or each other: a clash gets ` (2)`, ` (3)` added to the name. A file of the same name already in the output folder, that isn't in the list, is replaced.

## Stop a run

Click **Cancel** (the **Close** button while running) or close the dialog. The file being processed finishes, then the dialog closes; later files are skipped. OCR stops right away instead, and that file gets no result.

A file that fails part way leaves no result.

## Add a stamp to many files

Choose **Add stamp**, then set:

- **Stamp:** one of your stamps. If you have none, add one first with **Add Stamp...** or **Manage Stamps...** (see [Stamps](Stamps.md)).
- **Position:** one of 9 spots on the page, half an inch from the edges.
- **Pages:** **First page**, **Last page** or **All pages**.
- **Lock stamps (can't be moved, edited or deleted):** locks every placed stamp. This checkbox decides, not the stamp's own **Locked when placed**.

The stamp is placed as an annotation, the same as placing it by hand: text stamps fill in `${date}`, `${date-fa}`, `${time}` and `${user}`.

## Add watermarks, headers, page numbers or Bates numbers

Choose **Add watermark**, **Add header and footer**, **Add page numbers** or **Add Bates numbering**. They use the values you last confirmed with **OK** in **Add Watermark...**, **Add Header and Footer...**, **Add Page Numbers...** and **Add Bates Numbering...**. Set them up once in their dialog on any PDF, then run the batch.

- Every page of every file is marked; the dialog's **Pages** field isn't used.
- `{page}`, `{pages}` and `{file}` are filled in for each file; `{date}` is the day of the run.
- If there's nothing to add (e.g. every header and footer part is empty), **Run** says "Nothing to add: set it up in its dialog in the Document menu first".

For **Add Bates numbering**, set **Start at**. The first page of the first file gets that number, and numbering continues through the files in list order. A file that fails doesn't use up numbers. The next number is saved (it's the same value as **Start at** in **Add Bates Numbering...**), so the next run continues from there.

## Make files smaller

Choose **Compress / optimize**. Unused and duplicate objects are removed, and streams and fonts are compressed.

With **Downsample and re-encode images** checked:

- Images sharper than 1.5 × **Image resolution (DPI)** are scaled down to it (36 to 1200, default 150).
- Lossy (JPEG-type) images are re-encoded as JPEG at **JPEG quality (10-100)** (default 75). Lossless images keep their compression. Black-and-white images are left as they are.
- An image is only replaced when the result is smaller.

Note: watermarks, headers, numbers, compression and OCR rewrite the whole file, so a digital signature in it is no longer valid.

## Make scanned files searchable (OCR)

Choose **OCR (make searchable)** and enter the **Languages** of the text, joined with `+`, e.g. `fas+eng` for Persian and English. Empty means `eng`.

OCR uses [Tesseract](https://github.com/tesseract-ocr/tesseract), which needs a `<lang>.traineddata` file for each language:

1. Download it from [tessdata_fast](https://github.com/tesseract-ocr/tessdata_fast), e.g. `eng.traineddata`, `fas.traineddata`.
2. Put it in the `tessdata` folder next to your settings file: `%LOCALAPPDATA%\SumatraPDF\tessdata` for an installed SumatraPDF, `tessdata` next to `SumatraPDF.exe` for a portable one. The dialog shows this path under **Languages**.

SumatraPDF looks in these folders, in order:

1. `tessdata` in the settings folder.
2. `tessdata` next to `SumatraPDF.exe`.
3. The folder named by the `TESSDATA_PREFIX` environment variable.

If the file for the first language isn't in any of them, **Run** doesn't start and says: "OCR needs `<lang>.traineddata` (from github.com/tesseract-ocr/tessdata_fast) in `<settings folder>\tessdata`". A missing file for a later language (`eng` in `fas+eng`) makes each file fail instead.

How it works:

- Only pages without text are recognized; pages that already have text are left as they are.
- The page image is kept and the recognized text is added invisibly on top of it.
- Each page is read at 300 dpi and again at 100 dpi, and the reading that finds more text is kept: small print reads best at 300 dpi, large print (e.g. Persian body text) at 100 dpi.

Tip: for Persian, `fas.traineddata` from [tessdata_best](https://github.com/tesseract-ocr/tessdata_best) is larger and slower but may read better.

## Run from the command line

```
SumatraPDF.exe -batch <action> [-batch-out <folder>] <files or folders>
```

- `<action>`: `stamp`, `watermark`, `header-footer`, `page-numbers`, `bates`, `compress` or `ocr`.
- `-batch-out <folder>`: save results in that folder, created if needed. Without it, results go where the `BatchProcess` settings say (`UseOutputDir`, `OutputDir`, `OutputSuffix`): by default, next to each file with `_processed`.
- Folders are searched for `.pdf` files, sub-folders included.

All other options come from the `BatchProcess` settings, which keep the dialog's last values, and the `PageMarks` settings for marks. The action and `-batch-out` apply to this run only; they aren't saved. For `bates`, the next Bates number is saved.

No window opens. One line per file is printed: `ok: <file> => <result>` or `error: <file>: <reason>`. The exit code is 0 when every file worked, 1 otherwise. An unknown action, no PDFs, or a missing setup (no stamp, no `.traineddata`) prints the problem and exits with 1.

Example: `SumatraPDF.exe -batch compress -batch-out D:\small D:\scans`

## Tips

- Use a separate output folder when the input is a folder, so results aren't picked up by the next run.
- Use **Pages: Last page** with a signature stamp to sign the end of every contract.
- Set up a watermark on one document, check it, undo it with `Ctrl + Z`, then run it on the whole folder.
- Use `fas+eng` for Persian documents with English words or numbers.
- Password-protected PDFs fail with "the PDF is password protected": decrypt them first.

## Reference

### BatchProcess settings

Under `BatchProcess` in the settings file (**Settings → Open Advanced Settings File...**):

| Setting | Default | Meaning |
|---|---|---|
| `Action` | `compress` | `stamp`, `watermark`, `header-footer`, `page-numbers`, `bates`, `compress` or `ocr` |
| `Stamp` | | name of the `Stamps` entry to place |
| `StampPosition` | `bottom-right` | `top-left`, `top`, `top-right`, `left`, `center`, `right`, `bottom-left`, `bottom`, `bottom-right` |
| `StampPages` | `first` | `first`, `last` or `all` |
| `StampLocked` | `false` | lock placed stamps |
| `CompressImages` | `true` | downsample and re-encode images |
| `ImageDpi` | `150` | resolution images are downsampled to, 36 to 1200 |
| `JpegQuality` | `75` | JPEG quality, 10 to 100 |
| `OcrLanguage` | `eng` | Tesseract languages, e.g. `fas+eng` |
| `UseOutputDir` | `false` | `true`: save in `OutputDir`; `false`: next to each file with `OutputSuffix` |
| `OutputDir` | | output folder |
| `OutputSuffix` | `_processed` | added to each file's name |

The Bates **Start at** value is `PageMarks.BatesStart` (see [Page marks](Page-marks.md)).

### Command-line flags

| Flag | Meaning |
|---|---|
| `-batch <action>` | run one Batch Process action on the files and folders given, then exit |
| `-batch-out <folder>` | folder for `-batch` results |

## See also

- [Stamps](Stamps.md): create the stamps Batch Process places.
- [Page marks](Page-marks.md): set up watermarks, headers, page numbers and Bates numbers.
- [Persian and right-to-left text](Persian-and-RTL-text.md): Persian in stamps and page marks.
- [Command-line arguments](https://www.sumatrapdfreader.org/docs/Command-line-arguments): all flags.
