# Stamps

Stamps put a saved image (a company seal, a signature) or a short text (APPROVED, a date, your name) on a PDF page in one step. Pick them from the **Stamps ▼** toolbar button, the right-click menu or the [Command Palette](https://www.sumatrapdfreader.org/docs/Command-Palette).

**Available in the custom build (ali80) 3.7.2 or later.**

**Most of the time you click Stamps ▼, pick a stamp and click where it goes on the page.**

- **Image stamps:** any image, ideally a transparent `.png`, at a size you choose.
- **Text stamps:** text that can include today's date, the time and your name, filled in when you place it.
- **Persian dates:** `${date-fa}` puts the date in the Persian calendar with Persian digits.
- **Locked stamps:** a locked stamp can't be moved, resized, edited or deleted.
- **Manage Stamps:** add, edit, reorder and remove stamps in a dialog.
- **One toolbar button:** **Stamps ▼** lists every stamp, so stamps never crowd the toolbar.

## Place a stamp

- Click **Stamps ▼** on the toolbar and pick a stamp. The cursor becomes a crosshair: click on the page where the stamp's top-left corner goes. Press `Esc` to cancel.
- Right-click the page where the stamp goes, then **Create Under Cursor → (stamp name)**. With two or more stamps they're under **Create Under Cursor → Insert Stamp**.
- Press `Ctrl + K`, type the stamp's name, press `Enter`, then click on the page.
- Press the stamp's shortcut, if you gave it one, then click on the page.

After placing it, drag the stamp to move it and drag a corner to resize it (an image stamp keeps its proportions). `Ctrl + Z` undoes it. Save the PDF to keep it: `Ctrl + Shift + S` (**Save changes to existing PDF**).

Note: the rubber-stamp tool on the **Edit PDF** row places a standard PDF stamp (Approved, Draft, ...). Your own stamps are in **Stamps ▼**.

## Add an image stamp

1. Click **Stamps ▼ → Add Stamp...**. You can also right-click the page and choose **Create Under Cursor → Add Stamp...** or **Document → Add Stamp...**.
2. Pick an image.

The image is copied to `%LOCALAPPDATA%\SumatraPDF\stamps\` and saved as a stamp named after the file: `Company Seal.png` becomes "Company Seal". It's placed on the page right away. An image wider than 2 inches starts 2 inches wide.

You can also click **Add Image...** in [Manage Stamps](#manage-your-stamps).

## Add a text stamp

1. Open **Manage Stamps** (**Stamps ▼ → Manage Stamps...**).
2. Click **Add Text**.
3. Type a **Name** (shown in menus) and the **Text**. Optionally set **Text size**, **Text color**, **Width** and a **Shortcut**.
4. Click **Save**.

A text stamp is a bold, centered box with a border, dark red unless you pick a color. These are filled in when you place it:

| Variable | Becomes |
|---|---|
| `${date}` | today's date in your Windows date format |
| `${date-fa}` | today's date in the Persian calendar, Persian digits, year first: ۱۴۰۵/۰۹/۰۸ |
| `${time}` | the time, without seconds |
| `${user}` | your name: `Annotations.DefaultAuthor`, or your Windows user name |

Type `\n` for a new line, e.g. `تأیید شد\n${date-fa}`. Persian, Arabic and Hebrew text is laid out right to left in the Vazirmatn font (see [Persian and right-to-left text](Persian-and-RTL-text.md)).

## Manage your stamps

Open **Manage Stamps**:

- **Stamps ▼ → Manage Stamps...**
- **Settings → Manage Stamps...**
- Right-click the page, then **Document → Manage Stamps...** or **Create Under Cursor → Manage Stamps...**.
- Right-click the toolbar, then **Manage Stamps...**.
- `Ctrl + K`, then `Manage Stamps` (`CmdManageStamps`).

In the dialog:

- The list shows each stamp, marked *image* or *text* and *locked*.
- **Add Image...**, **Add Text**, **Up**, **Down** and **Delete** work on the list.
- Below it, edit the selected stamp: **Name**, **Image** (**Browse...** picks a new one), **Text**, **Width**, **Text size**, **Text color** (click the swatch for a color picker), **Shortcut** and **Locked when placed**.
- A stamp with an **Image** is an image stamp; without one, its **Text** is used.
- **Save** applies the changes at once (menus, the Stamps button, shortcuts). **Cancel** discards them.

Note: deleting a stamp leaves its image in the `stamps` folder, since documents or other stamps may use it.

## Lock a stamp

- Check **Locked when placed** for the stamp in Manage Stamps: every copy you place is locked.
- Right-click any placed stamp or other annotation, then **Lock / Unlock Annotation** (`CmdToggleAnnotationLock`). Run it again to unlock.

A locked annotation can still be selected, but it can't be moved, resized, edited or deleted until you unlock it. It uses the PDF Locked flag, which Acrobat honors too.

Tip: to make stamps impossible to remove, right-click the page and use **Document → Bake PDF**, which merges annotations into the page.

## Tips

- Use a transparent `.png` for seals and signatures so the page shows through.
- Give the stamps you use daily a **Shortcut**, e.g. `Ctrl + Alt + S`.
- Put `${user}` and `${date-fa}` in a text stamp to record who approved a document and when.
- Lock stamps that mustn't move by accident, like a seal over a signature.

## Reference

### Stamps setting

Manage Stamps writes the `Stamps` list in the settings file (**Settings → Open Advanced Settings File...**). You can edit it there too:

```
Stamps [
  [
    Name = Company Seal
    Image = stamps\Company Seal.png
    Width = 120
    Key = Ctrl+Alt+S
  ]
  [
    Name = تأیید شد
    Text = تأیید شد\n${date-fa} — ${user}
    Locked = true
  ]
]
```

| Field | Meaning |
|---|---|
| `Name` | shown in menus and the Command Palette |
| `Image` | full path, or a path relative to `%LOCALAPPDATA%\SumatraPDF` |
| `Text` | used when there's no `Image`; `\n` starts a new line |
| `Width` | width in points (72 per inch); 0 means the image's own size |
| `Color` | text stamps: text and border color, e.g. `#b00000` |
| `TextSize` | text stamps: font size in points; 0 means 14 |
| `Locked` | `true`: placed copies are locked |
| `Key` | keyboard shortcut |

### Commands

| Command | What it does |
|---|---|
| `CmdStampsMenu` | opens the list of stamps (the toolbar's **Stamps ▼**) |
| `CmdAddStamp` | picks an image, saves it as a stamp and places it |
| `CmdManageStamps` | opens Manage Stamps |
| `CmdInsertStamp` | places a stamp; e.g. in `Shortcuts`: `CmdInsertStamp width=100 locked C:\stamps\seal.png` (the path comes last) |
| `CmdToggleAnnotationLock` | locks or unlocks the annotation under the cursor or the selected one |

## See also

- [Persian and right-to-left text](Persian-and-RTL-text.md): the font and layout text stamps use.
- [Page marks](Page-marks.md): watermarks, headers, page numbers and Bates numbers on every page.
- [Batch Process](Batch-Process.md): put a stamp on many PDFs at once.
- [Customize Toolbar](Customize-toolbar.md): move or hide the Stamps button.
