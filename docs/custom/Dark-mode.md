# Dark Mode

Dark Mode makes both the window and the document pages dark with one click, for reading at night. It's the moon button on the toolbar.

**Available in the custom build (ali80) 3.7.3 or later.**

**Click the moon button on the toolbar; click the sun button to go back.**

- **Dark window:** menus, toolbar, tabs and sidebars use the dark theme.
- **Dark pages:** text turns light and the page background dark; photos and images keep their colors.
- **One switch:** the same button turns both back to light.
- **Remembered:** the setting is saved, so the app opens the way you left it.

## Turn Dark Mode on or off

- Click the moon button on the toolbar (a sun while Dark Mode is on).
- **Settings → Dark Mode**.
- Right-click the toolbar, then **Dark Mode**.
- `Ctrl + K`, then `Dark Mode` (`CmdToggleDarkMode`).

Turning it on picks your preferred dark theme (`LastDarkTheme`, **Dark** unless you changed it) and sets `DocumentColorsFollowTheme = smart`. Turning it off picks your preferred light theme and sets `DocumentColorsFollowTheme = off`, so pages show their own colors again.

## Darken only the window, or only the pages

- Window only: **Settings → Theme → Dark** (or another dark theme). Pages keep their colors.
- Pages only, this session: press `Shift + I`, or `Ctrl + K` then `Invert Colors` (`CmdInvertColors`). It swaps page colors, images included.
- Pages follow any theme: `Ctrl + K`, then `Make Document Colors Follow Theme...` (`CmdSetDocumentColorsFollowTheme`). It offers off, smart and legacy.

## Tips

- Use Dark Mode for reading; turn it off before checking colors or printing proofs.
- If a scanned page looks odd in Dark Mode, press `Shift + I` instead.
- Move the button or remove it in [Customize Toolbar](Customize-toolbar.md).

## Reference

| Setting | Dark Mode sets it to |
|---|---|
| `Theme` | your last dark theme (on) or last light theme (off) |
| `DocumentColorsFollowTheme` | `smart` (on) or `off` (off) |

## See also

- [Customize Toolbar](Customize-toolbar.md): place the Dark Mode button where you want it.
- [SumatraPDF manual](https://www.sumatrapdfreader.org/docs/SumatraPDF-documentation): themes and the `Themes` setting for your own.
