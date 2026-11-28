# Page marks

Page marks write a watermark, a header and footer, page numbers or Bates numbers into the pages of a PDF. Open them from the right-click menu under **Document**, or from the [Command Palette](https://www.sumatrapdfreader.org/docs/Command-Palette).

**Available in the custom build (ali80) 3.7.2 or later.**

**Most of the time you right-click the page, pick Document → Add Page Numbers... (or another mark), and click OK.**

- **Add Watermark:** text (CONFIDENTIAL) or an image across the page, see-through, rotated, over or behind the content.
- **Add Header and Footer:** up to six texts: left, center and right, at the top and the bottom of the page.
- **Add Page Numbers:** `Page {page} of {pages}`, or any format you type.
- **Add Bates Numbering:** a zero-padded number with a prefix and suffix, continuing from document to document.
- **Variables:** `{page}`, `{pages}`, `{date}`, `{file}` and `{bates}` are filled in on each page.
- **Persian text:** marks in Persian or Arabic are laid out right to left in the built-in Vazirmatn font.
- **No dialog:** a shortcut can apply the last used values straight away.

Marks are written into the page content, not added as annotations: they can't be selected, moved or deleted like a stamp. They work on PDF files only.

## Add page numbers

1. Open **Add Page Numbers...**:
   - Right-click the page, then **Document → Add Page Numbers...**.
   - Press `Ctrl + K`, then `Add Page Numbers` (`CmdAddPageNumbers`).
2. Set **Format** (default `Page {page} of {pages}`), **Start at** (the number of the first numbered page) and **Position**.
3. Optionally set the text style and **Pages** (see below).
4. Click **OK**.

The marks are added as one step: `Ctrl + Z` undoes them. A notification says "Added to the document. Save to keep it." Save with `Ctrl + Shift + S`, or right-click the page and use **Annotations → Save changes** or **Save to new file**.

Note: numbering counts the marked pages. With **Pages** `3-` and **Start at** `1`, page 3 shows 1.

## Add a watermark

1. Open **Add Watermark...**:
   - Right-click the page, then **Document → Add Watermark...**.
   - Press `Ctrl + K`, then `Add Watermark` (`CmdAddWatermark`).
2. Pick the **Type**:
   - **Text:** type the **Text** (default `CONFIDENTIAL`). Variables work here too.
   - **Image:** click **Browse...** next to **Image** and pick a file (this also switches **Type** to **Image**). **Image width (% of page)** sets its size, 1 to 100.
3. Set **Opacity (%)** (0 to 100), **Rotation (degrees)** (counter-clockwise, -360 to 360) and **Position**.
4. Pick the **Layer**: **Over page content** or **Behind page content**.
5. Click **OK**.

The watermark has its own **Font**, **Font size** and **Color** (default Helvetica, 72 pt, red, 30% opacity, 45°, center).

## Add a header and footer

1. Open **Add Header and Footer...**:
   - Right-click the page, then **Document → Add Header and Footer...**.
   - Press `Ctrl + K`, then `Add Header and Footer` (`CmdAddHeaderFooter`).
2. Type any of the six parts: **Header** **Left:**, **Center:**, **Right:** and **Footer** **Left:**, **Center:**, **Right:**. Leave a part empty to skip it.
3. Click **OK**.

Example: footer **Left** `{file}`, **Right** `{page} / {pages}`, header **Right** `{date}`.

If every part is empty, clicking **OK** shows "Nothing to add".

## Add Bates numbering

1. Open **Add Bates Numbering...**:
   - Right-click the page, then **Document → Add Bates Numbering...**.
   - Press `Ctrl + K`, then `Add Bates Numbering` (`CmdAddBatesNumbering`).
2. Set **Prefix**, **Start at**, **Digits** (1 to 20, padded with zeros), **Suffix** and **Position** (default bottom right).
3. Click **OK**.

With **Prefix** `ACME-` and **Digits** `6`, the first page gets `ACME-000001`.

After you click **OK**, **Start at** moves past the pages just numbered and is saved, so the next document continues the sequence. To number many files in one go, use [Batch Process](Batch-Process.md).

## Choose the pages

Type them in **Pages** at the bottom of every page-mark dialog:

- Empty or `all`: every page.
- `2`: one page. `5-7`: a range. `13-`: page 13 to the last page. `N`: the last page.
- Combine them with commas: `1, 3-5, 10-`.

If the range is invalid, a notification says so and the dialog stays open to fix it.

## Style the text

Every dialog has the same style rows:

- **Font:** a built-in font (`Helvetica`, `Times`, `Courier`, `Vazirmatn`) or any font installed in Windows, e.g. `Arial`.
- **Font size:** in points. `0` means the default (72 for a watermark, 10 for the others).
- **Color:** type a color like `#ff0000`, or click the swatch for a color picker.
- **Margin (points):** distance from the page edges, 72 per inch (default 36, i.e. half an inch). It applies to all four kinds of mark.

The watermark keeps its own font, size and color. Headers and footers, page numbers and Bates numbers share one font, size and color (default Helvetica, 10 pt, black).

## Use variables

| Variable | Becomes |
|---|---|
| `{page}` | the page's number, counting from **Start at** of **Add Page Numbers** |
| `{pages}` | the number on the last marked page |
| `{date}` | today's date, `2026-11-29` |
| `{file}` | the PDF's file name, e.g. `report.pdf` |
| `{bates}` | the page's Bates number, with its prefix and suffix |

Variables work in the watermark text, the header and footer parts and the page number format.

## Write marks in Persian

Type Persian or Arabic in any text field, e.g. footer **Center** `صفحه {page} از {pages}`.

- Each mark takes its direction from its first letter: a mark starting with a Persian word runs right to left.
- Letters missing from the chosen font (Helvetica has no Persian) come from the built-in Vazirmatn font. To use Vazirmatn for the whole mark, type `Vazirmatn` in **Font**.
- Variable values stay left to right inside Persian text, so `{date}` shows `2026-11-29`, not reversed.

See [Persian and right-to-left text](Persian-and-RTL-text.md).

## Apply the last values without the dialog

Every dialog remembers its values when you click **OK** (**Cancel** or `Esc` discards changes). Give a command a pages argument and it applies the last values at once, with no dialog: `CmdAddWatermark all`, `CmdAddPageNumbers 2-`.

Bind one to a key in `Shortcuts` (**Settings → Open Advanced Settings File...**):

```
Shortcuts [
  [
    Cmd = CmdAddPageNumbers 2-
    Key = Ctrl+Alt+P
  ]
]
```

## Tips

- Use **Over page content** on scanned pages: a scan is one big image that hides anything behind it.
- Use 20-30% **Opacity** so a watermark doesn't hide the text under it.
- Use **Rotation** `0` and **Position** **Top right** for a small "DRAFT" corner mark.
- Use **Pages** `2-` with **Start at** `1` to leave a cover page unnumbered.
- Try a mark on one document, check it, `Ctrl + Z`, then run it on a folder with [Batch Process](Batch-Process.md).

## Reference

### PageMarks settings

The dialogs keep their last values under `PageMarks` in the settings file (**Settings → Open Advanced Settings File...**):

| Setting | Default | Meaning |
|---|---|---|
| `WatermarkType` | `text` | `text` or `image` |
| `WatermarkText` | `CONFIDENTIAL` | text of a text watermark |
| `WatermarkImage` | | path of the image of an image watermark |
| `WatermarkFontName` | `Helvetica` | font of a text watermark |
| `WatermarkFontSize` | `72` | font size of a text watermark, in points |
| `WatermarkColor` | `#ff0000` | color of a text watermark |
| `WatermarkOpacity` | `30` | opacity, in percent |
| `WatermarkRotation` | `45` | degrees counter-clockwise |
| `WatermarkImageScale` | `50` | image width, in percent of the page width |
| `WatermarkPosition` | `center` | see positions below |
| `WatermarkLayer` | `over` | `over` or `behind` the page content |
| `HeaderLeft`, `HeaderCenter`, `HeaderRight` | | header parts |
| `FooterLeft`, `FooterCenter`, `FooterRight` | | footer parts |
| `PageNumberFormat` | `Page {page} of {pages}` | text of a page number |
| `PageNumberStart` | `1` | `{page}` on the first marked page |
| `PageNumberPosition` | `bottom` | see positions below |
| `BatesPrefix` | | text before a Bates number |
| `BatesSuffix` | | text after a Bates number |
| `BatesStart` | `1` | Bates number of the next numbered page; advances as pages are numbered |
| `BatesDigits` | `6` | digits, padded with zeros |
| `BatesPosition` | `bottom-right` | see positions below |
| `FontName` | `Helvetica` | font of headers, footers, page and Bates numbers |
| `FontSize` | `10` | their font size, in points |
| `TextColor` | `#000000` | their color |
| `Margin` | `36` | distance from the page edges, in points |

Positions: `top-left`, `top`, `top-right`, `left`, `center`, `right`, `bottom-left`, `bottom`, `bottom-right`.

### Commands

| Command | Dialog | With a pages argument |
|---|---|---|
| `CmdAddWatermark` | Add Watermark... | `CmdAddWatermark all` |
| `CmdAddHeaderFooter` | Add Header and Footer... | `CmdAddHeaderFooter all` |
| `CmdAddPageNumbers` | Add Page Numbers... | `CmdAddPageNumbers 2-` |
| `CmdAddBatesNumbering` | Add Bates Numbering... | `CmdAddBatesNumbering all` |

## See also

- [Batch Process](Batch-Process.md): add the same marks to many PDFs at once.
- [Stamps](Stamps.md): put a seal, signature or text stamp on one page.
- [Page tools](Page-tools.md): other page edits in the **Document** menu.
- [Persian and right-to-left text](Persian-and-RTL-text.md): how Persian text is laid out.
