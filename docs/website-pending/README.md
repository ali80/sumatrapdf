# Doc changes waiting for the sumatra-website repo

The website checkout (`../hack/webapps/sumatra-website`) isn't on this machine. Move these into its
`www/docs` and commit there with a `sumatra-website:` prefix, then delete this folder.

## New page

- `Batch-Process.md` → `www/docs/Batch-Process.md`. It links to `Stamps.md` and `Page-marks.md`: use the
  names those pages got, or drop the links if they don't exist yet.
- Add it to `SumatraPDF-documentation.md`, inside the `:columns` block of the editing / PDF tools group:
  `- [Batch Process](Batch-Process.md)`

## `Commands.md`

Add to the commands table:

| `CmdBatchProcess` | Batch Process... | Apply a stamp, watermark, header and footer, page numbers, Bates numbers, compression or OCR to many PDFs. Document operations menu. |

## `Command-line-arguments.md`

```
-batch <action> [-batch-out <folder>] <files or folders>
```

Runs one Batch Process action on the files and folders (sub-folders included) and exits, without a window.
`<action>` is `stamp`, `watermark`, `header-footer`, `page-numbers`, `bates`, `compress` or `ocr`.
`-batch-out` saves results in that folder; without it they go next to each file with the `BatchProcess.OutputSuffix`
suffix. Other options come from the `BatchProcess` settings. Prints `ok: <file> => <result>` or
`error: <file>: <reason>` per file; exit code 1 if any failed. See [Batch Process](Batch-Process.md).

## `Version-history.md`, in the next version's section

Main bullet:

- Batch Process (**Document operations → Batch Process...**) applies one action to many PDFs: place a saved stamp
  (first, last or all pages, optionally locked), add a watermark, header and footer, page numbers or Bates numbers
  (numbering continues across files), compress (downsample and re-encode images), or OCR scanned pages into
  searchable PDFs (Tesseract; Persian with `fas`). Originals are never changed: results go to a folder or next to
  each file with a suffix. Runs in the background with progress, cancel and a list of failed files. Also on the
  command line with `-batch`.

At the end of the section:

**New commands:**

- `CmdBatchProcess` : "Batch Process..."

**New command-line arguments:**

- `-batch <action>` : run a Batch Process action on files and folders, without a window
- `-batch-out <folder>` : folder for `-batch` results

## `Advanced-options-settings.md`

Generated: rerun `bun cmd/gen-settings.ts` with the website checkout present to add the `BatchProcess` section.
