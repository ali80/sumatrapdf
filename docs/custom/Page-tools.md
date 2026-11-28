# Page tools

Page tools change a PDF's pages: rotate, crop, insert blank pages or pages from another PDF, and split it into several files. Find them in the page's right-click **Document** menu or the [Command Palette](https://www.sumatrapdfreader.org/docs/Command-Palette).

**Available in the custom build (ali80) 3.7.2 or later.**

**Most of the time you rotate a scanned page that came out sideways: right-click it, then Document → Rotate Current Page Right.**

- **Rotate pages:** turn one page or a range by 90° or 180°, in the PDF itself, not just the view.
- **Crop pages:** trim margins by a number of points, or to a rectangle you draw.
- **Insert blank pages:** add one after the current page, or several anywhere.
- **Insert pages from a PDF:** copy pages of another PDF before or after any page.
- **Split a PDF:** write every N pages, or each range, to a file of its own.
- **Undo:** `Ctrl + Z` undoes rotate, crop and insert, until you save.

Rotate, crop and insert change the open document only. Save to keep them (see [Save or undo your changes](#save-or-undo-your-changes)). Split writes new files at once and leaves the open document as it is.

Note: page tools work on PDF files only, and only ones SumatraPDF can edit (the same ones you can annotate).

## Rotate pages

Rotation is stored in the PDF, so the page stays turned in every viewer once you save. Each rotation adds to the page's current one.

To rotate the current page:

- Right-click the page, then **Document → Rotate Current Page Right** (90° clockwise) or **Document → Rotate Current Page Left** (90° counterclockwise).
- `Ctrl + K`, then `Rotate Current Page Right` (`CmdPdfRotatePageRight`) or `Rotate Current Page Left` (`CmdPdfRotatePageLeft`).

To rotate several pages:

1. Right-click the page, then **Document → Rotate Pages...**, or press `Ctrl + K`, then `Rotate Pages...` (`CmdPdfRotatePages`).
2. In **Pages**, type a [page range](#page-ranges). It starts with the current page.
3. In **Rotate**, pick **90° clockwise**, **90° counterclockwise** or **180°**.
4. Click **Rotate**.

Note: **View → Rotate Left** / **Rotate Right** (`Ctrl + Shift + -` / `Ctrl + Shift + +`) only turn the view; the file isn't changed.

## Crop pages

1. Optional: hold `Ctrl` and drag a rectangle on the page around what you want to keep.
2. Right-click the page, then **Document → Crop Pages...**, or press `Ctrl + K`, then `Crop Pages...` (`CmdPdfCropPages`).
3. In **Pages**, type a [page range](#page-ranges). It starts with the current page, or the page you drew the rectangle on.
4. In **Margins**, type how much to cut, in points (72 points = 1 inch), measured on the page as it is shown:
   - `20`: 20 from every side.
   - `20, 40`: 20 from left and right, 40 from top and bottom.
   - `10, 20, 30, 40`: left, top, right, bottom.

   With a rectangle drawn, the margins are filled in to crop to it.
5. Click **Crop**. It's enabled once at least one margin is above 0.

Cropping sets the page's visible area (its CropBox). The content outside is hidden, not deleted.

To undo a crop, open **Crop Pages...**, type the pages and click **Remove Crop**: they show the whole sheet again.

## Insert a blank page

To add one blank page after the current page:

- Right-click the page, then **Document → Insert Blank Page**.
- `Ctrl + K`, then `Insert Blank Page` (`CmdPdfInsertBlankPage`).

The new page has the current page's size and orientation, and SumatraPDF goes to it.

To add several blank pages, or put one before a page:

1. Right-click the page, then **Document → Insert Pages...**, or press `Ctrl + K`, then `Insert Pages...` (`CmdPdfInsertPages`).
2. Leave **File** empty.
3. In **Pages**, type how many blank pages (1 to 1000).
4. In **Insert**, pick **After page** or **Before page** and type the page number. It starts with the current page.
5. Click **Insert**.

The blank pages have the size and orientation of the page you insert next to.

## Insert pages from another PDF

1. Right-click the page, then **Document → Insert Pages...**, or press `Ctrl + K`, then `Insert Pages...` (`CmdPdfInsertPages`).
2. Click **Browse...** and pick the PDF, or type its path in **File**. **Pages** fills in with all of its pages (`1-N`).
3. Optional: change **Pages** to a [page range](#page-ranges) of that PDF. The line shows how many pages it picks, or *not a PDF*.
4. In **Insert**, pick **After page** or **Before page** and type the page number.
5. Click **Insert**.

SumatraPDF goes to the first inserted page.

- Pages go in in their order in the source PDF; a page listed twice is inserted once.
- Annotations and form fields on the inserted pages are flattened into the page content.
- A password-protected source PDF can't be used.

## Split a PDF

1. Right-click the page, then **Document → Split PDF...**, or press `Ctrl + K`, then `Split PDF...` (`CmdPdfSplit`).
2. In **Split**, type either:
   - a number: `5` makes a file of every 5 pages; `1` (the default) a file per page.
   - ranges separated by `;`: `1-3; 4-9; 10-` makes three files. Each range uses the [page range](#page-ranges) syntax, so `1, 5; 2-4` works too.
3. In **Save as**, set the file name. `<N>` becomes the file's number. The default is `<name>-<N>.pdf` next to the PDF. **Browse...** picks a folder and name.
4. Click **Split**.

The line next to **Split** shows how many files it makes and how many already exist. Existing files are overwritten. A missing folder is created. When it's done, a notification says how many files it wrote and where.

- Without `<N>` in the name and more than one file, `-<N>` is added before `.pdf`.
- The split uses the document as shown, unsaved rotations, crops, inserts and annotations included.
- You can't split to the PDF's own file name. Split isn't offered for a one-page PDF.

## Save or undo your changes

Rotate, crop and insert change the open document only. A tab with changes asks to save them when you close it.

- `Ctrl + Shift + S`: save to the PDF you opened (`CmdSaveAnnotations`).
- `Ctrl + S`: save to a new file you pick (it suggests `<name> Copy.pdf`).
- Right-click the tab: **Save changes to existing PDF**, **Save changes to new PDF** or **Discard changes**.
- `Ctrl + Z` (**Undo**, `CmdUndo`): undo the last page edit. It goes back up to 16 page edits.

Note: **Redo** (`Ctrl + Shift + Z`) doesn't bring back an undone page edit.

Note: after a page edit, saving rewrites the whole file instead of appending to it, so existing digital signatures no longer verify.

## Tips

- Draw a rectangle with `Ctrl` + drag before **Crop Pages...** to crop to exactly what you see.
- Type `N` for the last page: `N` alone, or `3-N`.
- Use **Insert Blank Page** to add a page for notes, then annotate it.
- Use **Split** with `1` to turn every page into its own PDF.
- Bind a page tool to a key: add a [custom shortcut](https://www.sumatrapdfreader.org/docs/Commands) for its command, e.g. `CmdPdfRotatePageRight`.
- Put a page tool on the toolbar with [Customize Toolbar](Customize-toolbar.md).

## Page ranges

**Pages** fields take page numbers and ranges separated by commas (the dialog's hint: `Ranges: 2, 5-7, 13-`):

| You type | Pages |
|---|---|
| `2` | page 2 |
| `5-7` | pages 5, 6 and 7 |
| `13-` | page 13 to the last page |
| `N` | the last page |
| `1, 3, 8-N` | pages 1, 3 and 8 to the last |

Pages are used in page order, each once. The line next to **Pages** shows how many pages the range picks; the action button stays disabled until the range is valid.

## Commands

| Command | Name | Where |
|---|---|---|
| `CmdPdfRotatePageLeft` | Rotate Current Page Left | **Document** menu, palette |
| `CmdPdfRotatePageRight` | Rotate Current Page Right | **Document** menu, palette |
| `CmdPdfRotatePages` | Rotate Pages... | **Document** menu, palette |
| `CmdPdfCropPages` | Crop Pages... | **Document** menu, palette |
| `CmdPdfInsertBlankPage` | Insert Blank Page | **Document** menu, palette |
| `CmdPdfInsertPages` | Insert Pages... | **Document** menu, palette |
| `CmdPdfSplit` | Split PDF... | **Document** menu, palette |

None has a default shortcut. **Insert Pages...** and **Split PDF...** aren't available when file access is restricted.

## See also

- [Page marks](Page-marks.md): watermarks, headers and footers, page numbers and Bates numbering, in the same **Document** menu.
- [Bookmark editing](Bookmark-editing.md): add and reorder bookmarks, saved the same way.
- [Batch Process](Batch-Process.md): stamp, mark or compress many PDFs at once.
- [Stamps](Stamps.md): put an image or text stamp on a page.
