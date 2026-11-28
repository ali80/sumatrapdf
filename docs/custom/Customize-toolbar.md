# Customize Toolbar

Customize Toolbar chooses which buttons the toolbar has and in what order, any command included. Right-click the toolbar to open it.

**Available in the custom build (ali80) 3.7.3 or later.**

**Right-click the toolbar, choose Customize Toolbar..., double-click buttons to add or remove them, then click Save.**

- **Add buttons:** standard buttons, extras with icons (Save, Undo, Command Palette, ...) or any command as a text button.
- **Remove buttons:** hide the ones you never use to keep the toolbar short.
- **Reorder:** move buttons up and down, and add separators.
- **Reset:** go back to the standard toolbar.

## Open Customize Toolbar

- Right-click the toolbar, then **Customize Toolbar...**.
- **Settings → Customize Toolbar...**.
- `Ctrl + K`, then `Customize Toolbar` (`CmdCustomizeToolbar`).

## Add a button

1. In the right list, find the button. Type in **Find** to narrow the list, e.g. `rotate`.
2. Select where it goes in the left list (it's added after the selected button).
3. Click **< Add**, or double-click it in the right list.
4. Click **Save**.

The right list has, in order: a separator, the page number box, the standard buttons you don't have yet, extra buttons with icons, then every other command. Buttons marked *text* show their name instead of an icon.

## Remove a button

Select it in the left list and click **Remove >**, or double-click it. Click **Save**.

## Change the order

Select a button in the left list and click **Up** or **Down**. Add **--- separator ---** to group buttons. Click **Save**.

## Go back to the standard toolbar

Click **Reset**, then **Save**.

## Tips

- Remove buttons whose shortcut you already know, like Previous Page (`P`) and Next Page (`N`).
- Add **Save** if you edit PDFs often.
- Stamps don't get buttons of their own: the **Stamps ▼** button lists them all (see [Stamps](Stamps.md)).
- Changes apply as soon as you click **Save**; **Cancel** leaves the toolbar as it was.

## Reference

Customize Toolbar writes `ToolbarCustomLayout` in the settings file (**Settings → Open Advanced Settings File...**): command names in order, `|` for a separator and `PageInfo` for the page number box. Empty means the standard toolbar.

```
ToolbarCustomLayout = CmdOpenFile CmdPrint | PageInfo CmdZoomOut CmdZoomCustom CmdZoomIn | CmdFindFirst CmdToggleDarkMode CmdStampsMenu
```

A command with an icon shows its icon; any other command shows its name.

Buttons from `Shortcuts` entries with `ToolbarText` or `ToolbarSvgIcon` come after these.

## See also

- [Dark Mode](Dark-mode.md): the moon button.
- [Stamps](Stamps.md): the Stamps button.
- [Commands](https://www.sumatrapdfreader.org/docs/Commands): the command names `ToolbarCustomLayout` and `Shortcuts` use.
