# Bookmark editing

Bookmark editing adds, renames, deletes and reorders a PDF's bookmarks (its outline) and changes where they go. Do it in the **Bookmarks** sidebar, from its right-click menu, with keys, or by dragging.

**Available in the custom build (ali80) 3.7.2 or later.**

**Most of the time you scroll to a heading, press `Ins` in the Bookmarks sidebar and type the bookmark's name.**

- **Add:** a bookmark to the current view, named after the selected text or the page (`Ins`).
- **Rename:** edit a bookmark's title in place (`F2`).
- **Delete:** remove a bookmark and the bookmarks under it (`Del`).
- **Move:** up or down among its siblings (`Alt + Shift + Up` / `Down`).
- **Indent / outdent:** make it a child of the bookmark above, or move it up a level (`Alt + Shift + Right` / `Left`).
- **Drag and drop:** drag a bookmark onto, before or after another.
- **Set destination:** point a bookmark at the current view.

Edits go into the PDF's outline, so other PDF readers see them once you save (see [Save or undo your edits](#save-or-undo-your-edits)).

Note: bookmark editing works on PDF files SumatraPDF can edit (the same ones you can annotate). Bookmarks generated from headings, attachments in the sidebar and other formats' tables of contents can't be edited.

Open the Bookmarks sidebar with **View → Show Bookmarks** or `F12`. The keys below work when the bookmarks tree has the focus: click a bookmark first.

## Add a bookmark

1. Go to the place the bookmark should open: page and scroll position.
2. Optional: select text for its title, e.g. a heading. Its first line is used.
3. Add it:
   - Press `Ins` in the bookmarks tree.
   - Right-click a bookmark, then **Add Bookmark**.
   - Right-click the page, then **Document → Add Bookmark**.
   - `Ctrl + K`, then `Add Bookmark` (`CmdTocAddBookmark`).
4. Type the title and press `Enter`.

The new bookmark goes after the selected bookmark, at the same level. With none selected, it goes at the end of the top level. Without selected text it's named `Page 12` (the page's label). The Bookmarks sidebar opens if the PDF had none.

## Rename a bookmark

1. Select the bookmark, then:
   - Press `F2`.
   - Right-click it, then **Rename Bookmark**.
   - `Ctrl + K`, then `Rename Bookmark` (`CmdTocRenameBookmark`).
2. Type the new title and press `Enter`. `Esc` cancels.

An empty or unchanged title leaves the bookmark as it was. A Persian, Arabic or Hebrew title is edited right to left.

## Delete a bookmark

Select the bookmark, then:

- Press `Del`.
- Right-click it, then **Delete Bookmark**.
- `Ctrl + K`, then `Delete Bookmark` (`CmdTocDeleteBookmark`).

The bookmarks under it are deleted too. There's no confirmation: `Ctrl + Z` brings them back.

## Move a bookmark

### Up or down

Moves the bookmark past its neighbor at the same level. Select it, then:

- Press `Alt + Shift + Up` or `Alt + Shift + Down`.
- Right-click it, then **Move Up** or **Move Down**.
- `Ctrl + K`, then `Move Bookmark Up` (`CmdTocMoveBookmarkUp`) or `Move Bookmark Down` (`CmdTocMoveBookmarkDown`).

### Indent or outdent

**Indent** makes the bookmark the last child of the bookmark above it. **Outdent** moves it out of its parent, right after it. Select it, then:

- Press `Alt + Shift + Right` (indent) or `Alt + Shift + Left` (outdent). In a right-to-left sidebar the arrows are swapped.
- Right-click it, then **Indent** or **Outdent**.
- `Ctrl + K`, then `Indent Bookmark` (`CmdTocIndentBookmark`) or `Outdent Bookmark` (`CmdTocOutdentBookmark`).

The bookmarks under it move with it.

### Drag and drop

Drag a bookmark in the sidebar and drop it:

- **onto** another bookmark: it becomes that bookmark's last child.
- **before** or **after** another bookmark: it goes there, at that bookmark's level.

Press `Esc` while dragging to cancel. You can't drop a bookmark into its own children.

## Set a bookmark's destination

Points an existing bookmark at the current view, keeping its title and place.

1. Go to the page and scroll position it should open.
2. Select the bookmark, then:
   - Right-click it, then **Set Destination to Current View**.
   - `Ctrl + K`, then `Set Bookmark Destination to Current View` (`CmdTocSetBookmarkDest`).

The bookmark then opens that page scrolled to the top of the view as it is now. It stores no zoom, so following it keeps the reader's zoom. **Add Bookmark** stores the same kind of destination.

## Save or undo your edits

Each edit is one undo step and changes the open document only. A tab with changes asks to save them when you close it.

- `Ctrl + Shift + S`: save to the PDF you opened (`CmdSaveAnnotations`).
- `Ctrl + S`: save to a new file you pick.
- Right-click the tab: **Save changes to existing PDF**, **Save changes to new PDF** or **Discard changes**.
- `Ctrl + Z` undoes the last edit; `Ctrl + Shift + Z` redoes it.

## Tips

- Select a heading's text before `Ins` to name the bookmark after it.
- Build a hierarchy fast: add bookmarks in order with `Ins`, then indent the sub-entries with `Alt + Shift + Right`.
- Clear the sidebar's filter box before editing: while it filters, only **Add Bookmark** works, and dragging is off.
- The right-click menu shows only the edits that apply to the clicked bookmark, e.g. no **Outdent** at the top level.
- Bind an edit to a key with a [custom shortcut](https://www.sumatrapdfreader.org/docs/Commands), e.g. `CmdTocSetBookmarkDest`.

## Commands

| Command | Name | Key in the sidebar |
|---|---|---|
| `CmdTocAddBookmark` | Add Bookmark | `Ins` |
| `CmdTocRenameBookmark` | Rename Bookmark | `F2` |
| `CmdTocDeleteBookmark` | Delete Bookmark | `Del` |
| `CmdTocMoveBookmarkUp` | Move Bookmark Up | `Alt + Shift + Up` |
| `CmdTocMoveBookmarkDown` | Move Bookmark Down | `Alt + Shift + Down` |
| `CmdTocIndentBookmark` | Indent Bookmark | `Alt + Shift + Right` |
| `CmdTocOutdentBookmark` | Outdent Bookmark | `Alt + Shift + Left` |
| `CmdTocSetBookmarkDest` | Set Bookmark Destination to Current View | |

The keys are fixed and work only in the focused bookmarks tree; the commands have no other default shortcut. Run from the [Command Palette](https://www.sumatrapdfreader.org/docs/Command-Palette), the commands other than **Add Bookmark** act on the bookmark selected in the sidebar and are offered only when the PDF has bookmarks. Bookmark editing isn't available when file access is restricted.

## See also

- [Page tools](Page-tools.md): rotate, crop, insert and split pages, saved the same way.
- [Page marks](Page-marks.md): watermarks, headers and footers, page numbers.
- [Measuring](Measuring.md): measure distances and areas on a page.
