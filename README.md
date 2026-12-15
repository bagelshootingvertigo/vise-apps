# vise-apps: one phone folder for every mod app

The phone in the title has 16 places and the game's own apps take 15, so VISE can put only one mod icon on it.
This mod puts a folder there instead. Every other mod app that adds an icon (`vise.gameui.phone.app_add`)
lands in the folder, with its own icon and name, and opens from it as if its own icon had been chosen.
The apps are not changed and need not know about the folder.

- Choose the folder's round icon on the phone: a dark home screen with a rounded folder and the apps' round
  icons in rows of three.
- Up, down, left, right choose an app, A opens it, B closes the folder.
- An app chosen in the folder takes the phone's display straight from it: the folder stays on the display
  until the app asks for it, so the phone's home screen does not show in between. (While the app sets up its
  own, the game shows the phone's lock screen for a blink; that moment is the game's.)
- Words follow the game's language (de, en, fr, es, it, pt, pl).

Needs the title **1.0.2.1** and [VISE](https://github.com/letilav0/VISE) **0.5.0 or 0.6.0** (its runner bundle: `plugins\vise-luau.asi`
and the UI kit in `scripts\lib\`).

## For mod authors: nothing to do

- You do **not** have to build anything into your app. There are **no integration requirements**: no API, no
  dependency, no code change, no update.
- The folder works **natively with all VISE-based mod apps**: any app that adds a phone icon through VISE lands in
  the folder automatically.
- Players with more than one mod app just install vise-apps next to your mod, and that is it.
- You are welcome to list vise-apps as an **optional requirement** of your mod ("recommended if you use several
  phone apps"), with a link to https://github.com/bagelshootingvertigo/vise-apps/releases.
- License: vise-apps is under the **GNU GPL 3.0 or later**. Linking to it or listing it as an optional requirement
  is always fine. If you redistribute it, bundle it or publish a modified version, the GPL and the attribution
  term in NOTICE apply (see License below).

## Install

Close the game first: while it runs, the files are locked.

1. Install VISE (0.5.0 or 0.6.0) as its own instructions say.
2. Download `vise-apps-<version>.zip` from the [releases](https://github.com/bagelshootingvertigo/vise-apps/releases).
3. Copy the contents of its `bin\` folder into your VISE `bin\` folder (next to the runner `.exe`):
   ```
   bin\plugins\vise-phone-folder.asi
   bin\scripts\vise_phone_folder.luau
   bin\scripts\lib\vise_phone_folder_app.luau
   bin\scripts\lib\vise_phone_folder_icon.png
   ```
4. Start the game through VISE. `vise.log` shows `vise-phone-folder: loaded` and
   `vise_phone_folder: ... the folder's icon is on the phone`.

Mod apps you already have need nothing: they land in the folder on their own.

## Update

Close the game and copy the new zip's `bin\` folder over yours, replacing every file.

## Uninstall

Close the game and delete the four files above. Every mod app then puts its own icon on the phone again
(there is room for one).

## Files

```
plugins/vise-phone-folder.asi              the plugin: keeps the apps' icons for the folder
scripts/vise_phone_folder.luau             starts the folder
scripts/lib/vise_phone_folder_app.luau     the folder (icon, drawing, input)
scripts/lib/vise_phone_folder_icon.png     its icon
```

The folder draws with VISE's UI kit (`ui_kit_draw.luau`, `ui_kit_font.luau`, `ui_kit_atlas.png` in `scripts/lib`).

## How it works

After loading every plugin, VISE hands its game UI table to `vise-luau.asi` through that plugin's export
`vise_luau_set_gameui_bridge`, looked up by name. VISE loads plugins in name order, so `vise-phone-folder.asi`
comes after `vise-luau.asi` and points that export at a function of its own before VISE calls it. VISE then
calls ours: it copies the table, puts its own `app_add`, `app_remove`, `app_poll`, `app_lock` and
`picture_load` in the copy (each hands on to VISE's) and gives the copy to `vise-luau`. No code of VISE is
changed.

- The folder script's icon (name `vise_phone_folder`) goes on to VISE: it is the one tile on the phone.
- Any other app is kept in the plugin and gets an id of its own. Its `app_poll` reports its icon chosen once
  the folder opens it.
- Apps that added their icon before the folder did keep VISE's tile until the folder comes; then their tiles
  are taken off the phone and they are in the folder.
- `picture_load` is watched only to learn each icon's picture name, so the folder can draw it.
- Only a table it knows is changed: version 1 and at least VISE 0.5.0's size (0.6.0 adds four map functions at
  the end; the whole table is copied). For any other it hands VISE's own table on untouched and every app keeps its own tile, as without this mod.

The plugin and the script talk over VISE's event bus:

| event | from | payload |
| --- | --- | --- |
| `vise-phone-folder:ask` | script | `{}` |
| `vise-phone-folder:apps` | plugin | `{ folder, apps = { { id, name, label, icon, picture, locked } } }`, again whenever the list changes |
| `vise-phone-folder:open` | script | `{ id }` |

## Building and tests

    plugin\build.cmd                       builds plugin\build\vise-phone-folder.asi and runs its tests
    ..\vise-trailer\build\tests\luau_runner.exe tests\folder_test.luau scripts\lib ..\vise-trailer\tests\lib

`plugin/third_party/vise-include` holds VISE 0.5.0's SDK headers and `game_ui.hpp` (MIT, see its LICENSE).

The Luau tests run with the test runner and UI-kit copies of
[vise-trailer](https://github.com/bagelshootingvertigo/vise-trailer) (checked out next to this folder).

## License

vise-apps is free software under the **GNU General Public License v3.0 or later** ([LICENSE](LICENSE)), with an
**attribution term** (GPLv3 section 7(b)) in [NOTICE](NOTICE): every fork, modified version or work based on it
must keep the NOTICE file and name this project as its basis in its README and in the notes of every release:

> Based on vise-apps by bagelshootingvertigo (https://github.com/bagelshootingvertigo/vise-apps)

The VISE headers in `plugin/third_party/vise-include` keep their MIT license. This project is not affiliated with
the title's developer or publisher.
