# vise-apps: one phone folder for every mod app, and a Mod settings tab

The phone in the title has 16 places and the game's own apps take 15, so VISE can put only one mod icon on it.
This mod puts a folder there instead. Every other mod app that adds an icon (`vise.gameui.phone.app_add`)
lands in the folder, with its own icon and name, and opens from it as if its own icon had been chosen.
The apps are not changed and need not know about the folder.

- Choose the folder's round icon on the phone: a dark home screen with a rounded folder and the apps' round
  icons in rows of three.
- Up, down, left, right choose an app, A opens it, B closes the folder.
- An app chosen in the folder gets the phone as if its own icon had been chosen on the home screen: the phone
  has its own display back before the app opens. That works for apps that draw on the phone's own display and
  for apps that put one of their own on it; the latter show the phone's display until theirs is ready.
- Words follow the game's language (de, en, fr, es, it, pt, pl).
- **Mod settings**: a tab in the game's own Settings for the switches of every mod that offers some (see below).

Needs the title **1.0.2.1** and [VISE](https://github.com/letilav0/VISE) **0.5.0 or 0.6.0** (its runner bundle: `plugins\vise-luau.asi`
and the UI kit in `scripts\lib\`).
The Mod settings tab needs VISE **0.6.0 or later**.

## For mod authors: nothing to do for the folder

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

## Mod settings: a tab in the game's own Settings (0.2.0)

`vise-mod-settings.asi` adds a tab **Mod settings** to the game's Settings (in the game's language:
Mod-Einstellungen, Paramètres des mods, ...), next to the game's own tabs. Every mod that offers switches gets a
section there, with the game's own On/Off rows: the game's look, the game's controls, no hotkey. A switch acts at
once; the mod keeps the choice. With no mod offering anything, there is no tab.

- Needs VISE **0.6.0 or later** in the game (game function hooks, ABI 1.6/1.7) and title 1.0.2.1. On anything else
  it changes nothing and says why in `vise.log`.
- Before it changes anything it checks the bytes of every game function it uses; if another mod has changed them,
  it stays out.
- It is a plugin of its own: the folder works without it, and it works without the folder.

### For mod authors: offering switches

Nothing to install with your mod and nothing to require: your script and the plugin talk on VISE's event bus.
Without vise-apps your script simply gets no "set".

| event | from | payload |
| --- | --- | --- |
| `vise-mod-settings:offer` | your mod | `{ id = "my_mod", title = "My mod", rows = { { key = "fog", label = "Fog", on = true }, ... } }` |
| `vise-mod-settings:set` | plugin | `{ id = "my_mod", key = "fog", on = false }`: the player switched; keep it and offer again |
| `vise-mod-settings:gone` | your mod | `{ id = "my_mod" }`, when your script unloads |
| `vise-mod-settings:ask` | plugin | `{}`: offer again (sent when the plugin starts) |

Offer when your script loads and again after every "set" and when the game's language changes; send the title
and labels in the game's language. A short example:

```lua
local on = vise.storage.get("fog") ~= false
local function offer()
    vise.events.emit("vise-mod-settings:offer", { id = "my_mod", title = "My mod",
        rows = { { key = "fog", label = "Fog", on = on } } })
end
vise.events.on("vise-mod-settings:ask", offer)
vise.events.on("vise-mod-settings:set", function(p)
    if p.id == "my_mod" and p.key == "fog" then
        on = p.on
        vise.storage.set("fog", on)
        offer()
    end
end)
vise.on_unload(function(reason)
    if reason ~= "shutdown" then
        vise.events.emit("vise-mod-settings:gone", { id = "my_mod" })
    end
end)
offer()
```

Luau scripts do not run while the pause menu (and with it the Settings) is open: a "set" reaches your script when
the player is back in the game.

The way into the game's Settings follows [LARP Native Settings](https://git.gtahub.st/rdtg/native-settings) by rdtg
(GPL-3.0), whose widgets come from CNF's Graphics menu and [BBC Mods](https://github.com/fxceless/bbc-mods) by
fxceless. Thank you.

## Install

Close the game first: while it runs, the files are locked.

1. Install VISE (0.5.0 or 0.6.0) as its own instructions say.
2. Download `vise-apps-<version>.zip` from the [releases](https://github.com/bagelshootingvertigo/vise-apps/releases).
3. Copy the contents of its `bin\` folder into your VISE `bin\` folder (next to the runner `.exe`):
   ```
   bin\plugins\vise-phone-folder.asi
   bin\plugins\vise-mod-settings.asi
   bin\scripts\vise_phone_folder.luau
   bin\scripts\lib\vise_phone_folder_app.luau
   bin\scripts\lib\vise_phone_folder_icon.png
   ```
4. Start the game through VISE. `vise.log` shows `vise-phone-folder: loaded` and
   `vise_phone_folder: ... the folder's icon is on the phone`.
   With VISE 0.6.0 it also shows `vise-mod-settings: ready: the Settings get a tab for the mods' switches`.

Mod apps you already have need nothing: they land in the folder on their own.

## Update

Close the game and copy the new zip's `bin\` folder over yours, replacing every file.

## Uninstall

Close the game and delete the five files above. Every mod app then puts its own icon on the phone again
(there is room for one).

## Files

```
plugins/vise-phone-folder.asi              the plugin: keeps the apps' icons for the folder
plugins/vise-mod-settings.asi              the Mod settings tab in the game's Settings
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

    plugin\build.cmd                       builds plugin\build\vise-phone-folder.asi and vise-mod-settings.asi, runs their tests
    ..\vise-trailer\build\tests\luau_runner.exe tests\folder_test.luau scripts\lib ..\vise-trailer\tests\lib

`plugin/third_party/vise-include` holds VISE 0.5.0's SDK headers and `game_ui.hpp` (MIT, see its LICENSE).
`plugin/third_party/vise-sdk-0.6.2` holds VISE 0.6.2's `vise.h` (MIT) for the Mod settings plugin.

The Luau tests run with the test runner and UI-kit copies of
[vise-trailer](https://github.com/bagelshootingvertigo/vise-trailer) (checked out next to this folder).

## License

vise-apps is free software under the **GNU General Public License v3.0 or later** ([LICENSE](LICENSE)), with an
**attribution term** (GPLv3 section 7(b)) in [NOTICE](NOTICE): every fork, modified version or work based on it
must keep the NOTICE file and name this project as its basis in its README and in the notes of every release:

> Based on vise-apps by bagelshootingvertigo (https://github.com/bagelshootingvertigo/vise-apps)

The VISE headers in `plugin/third_party/vise-include` keep their MIT license. This project is not affiliated with
the title's developer or publisher.
