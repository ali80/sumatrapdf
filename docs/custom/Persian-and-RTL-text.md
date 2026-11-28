# Persian and right-to-left text

Text you add to a PDF in Persian, Arabic or Hebrew (free text, text stamps, page marks) is laid out right to left in Vazirmatn, a Persian font built into this build.

**Available in the custom build (ali80) 3.7.2 or later.**

**Type Persian into a free text box or a text stamp and it comes out right: letters joined, words in order, in Vazirmatn.**

- **Right-to-left layout:** each line takes its direction from its first letter, so Persian lines run right to left and English lines left to right.
- **Mixed text:** Latin words and numbers inside Persian stay in place: "سلام اسم من ali هست".
- **Vazirmatn built in:** used automatically for right-to-left text; no font to install.
- **Persian dates:** `${date-fa}` in a text stamp gives ۱۴۰۵/۰۹/۰۸.
- **Better fallback:** Persian in a PDF whose own fonts lack it is shown in Vazirmatn instead of Segoe UI.

## Write Persian in a free text box

1. Click **Free Text** on the toolbar (or press `Ctrl + K` and type `Free Text`), click on the page and type.
2. Press `Esc` or click outside to finish.

If the text has Persian, Arabic or Hebrew in it and you haven't picked a font, it switches to Vazirmatn by itself.

Tip: for right-aligned boxes by default, set `Annotations.FreeTextAlignment = right` in the settings file.

## Pick the font yourself

Select the free text, then click the font chip on its toolbar:

- **Vazirmatn**: the built-in Persian font.
- **Courier**, **Helvetica**, **Times**: the PDF standard fonts. They don't have Persian letters.
- **Other Font (Embedded)...**: any font installed in Windows, e.g. B Nazanin. It's embedded in the PDF so others see it too.

To use another font for all new right-to-left text, set `Annotations.FreeTextRtlFont` in the settings file (**Settings → Open Advanced Settings File...**), e.g. `FreeTextRtlFont = B Nazanin`. Leave it empty to turn the automatic switch off.

## Put a Persian date or text in a stamp

Make a text stamp in **Manage Stamps** with text like `تأیید شد\n${date-fa}`. `${date-fa}` becomes today's date in the Persian calendar with Persian digits, year first. See [Stamps](Stamps.md).

## Tips

- Use `${date-fa}` rather than `${date}` when your Windows date format isn't Persian.
- Start a line with a Persian word to make it right to left; start with a Latin word to make it left to right.
- For OCR of scanned Persian pages, use `fas.traineddata` (see [Batch Process](Batch-Process.md)).

## Reference

| Setting | Default | Meaning |
|---|---|---|
| `Annotations.FreeTextRtlFont` | `Vazirmatn` | font for new right-to-left free text and text stamps that have no font chosen; empty: no switch |
| `Annotations.FreeTextAlignment` | `left` | alignment of new free text: `left`, `center` or `right` |

Vazirmatn (SIL Open Font License) is bundled from [github.com/rastikerdar/vazirmatn](https://github.com/rastikerdar/vazirmatn).

## See also

- [Stamps](Stamps.md): text stamps with Persian dates.
- [Page marks](Page-marks.md): Persian headers, footers and watermarks.
- [Batch Process](Batch-Process.md): OCR for Persian scans.
