-- Runs scripts/vise_phone_folder.luau (with scripts/lib/vise_phone_folder_app.luau) against a fake VISE
-- and a stand-in for the plugin vise-phone-folder.asi on the event bus.
-- What it can't show: the phone, the game's drawing and the real plugin in game.
-- Run from the vise-apps folder: luau_runner tests\folder_test.luau scripts\lib <vise lib dir>

local passed, failed = 0, 0
local function check(cond: any, what: string)
    if cond then
        passed += 1
    else
        failed += 1
        print("  FAIL: " .. what)
    end
end

local function joaat(s: string): number
    local h = 0
    for i = 1, #s do
        h = bit32.band(h + string.byte(string.lower(s), i), 0xFFFFFFFF)
        h = bit32.band(h + bit32.lshift(h, 10), 0xFFFFFFFF)
        h = bit32.bxor(h, bit32.rshift(h, 6))
    end
    h = bit32.band(h + bit32.lshift(h, 3), 0xFFFFFFFF)
    h = bit32.bxor(h, bit32.rshift(h, 11))
    return bit32.band(h + bit32.lshift(h, 15), 0xFFFFFFFF)
end
local function deep_copy(v: any): any
    if type(v) ~= "table" then
        return v
    end
    local t = {}
    for k, x in v do
        t[k] = deep_copy(x)
    end
    return t
end

local NO_HANDLE = string.rep("\0", 16)
local PED, PHONE = "PLAYER-PED-00001", "PHONE-ENTITY-001"
local W: any

local N: { [string]: (...any) -> ...any } = {}
N["PLAYER::PLAYER_PED_ID"] = function()
    return PED
end
N["MOBILE::_GET_MOBILE_PHONE_MODEL_FOR_PED"] = function()
    return 0x1234
end
N["ENTITY::_GET_ENTITY_ATTACHED_TO_PED_RIGHT_HAND"] = function()
    return if W.phone_open then PHONE else NO_HANDLE
end
N["ENTITY::_GET_ENTITY_ATTACHED_TO_PED_LEFT_HAND"] = function()
    return NO_HANDLE
end
N["ENTITY::GET_ENTITY_MODEL"] = function(h)
    return if h == PHONE then 0x1234 else 0
end
N["ENTITY::DOES_ENTITY_EXIST"] = function(h)
    return h == PHONE and W.phone_open
end
N["GRAPHICS::_ALLOCATE_RENDER_TARGET"] = function()
    W.rts += 1
    return 5
end
N["GRAPHICS::_DEALLOCATE_RENDER_TARGET"] = function()
    W.rts -= 1
end
N["GRAPHICS::_UPDATE_RENDER_TARGET_ON_ENTITY"] = function(_e, _slot, rt)
    W.rt_on = rt
    return 0
end
N["HUD::_GET_ENTITY_RENDER_TARGET_ID"] = function()
    return W.rt_on -- 3: the phone's own display
end
N["HUD::GET_DEFAULT_SCRIPT_RENDERTARGET_RENDER_ID"] = function()
    return 0
end
N["HUD::SET_TEXT_RENDER_ID"] = function(id)
    W.render_id = id
end
N["GRAPHICS::GET_ACTUAL_SCREEN_RESOLUTION"] = function(bw, bh)
    buffer.writei32(bw, 0, 1920)
    buffer.writei32(bh, 0, 1080)
end
N["GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD"] = function()
    return false
end
N["ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS"] = function()
    return 0, 0, 0
end
N["LOCALIZATION::GET_CURRENT_LANGUAGE"] = function()
    return W.lang
end
N["PAD::IS_CONTROL_PRESSED"] = function(_pad, h)
    return W.controls[h] == true and not W.disabled[h]
end
N["PAD::DISABLE_CONTROL_ACTION"] = function(_pad, h)
    W.disabled[h] = true
end
N["MISC::GET_FRAME_COUNT"] = function()
    return W.frame_no
end
N["GRAPHICS::_IS_TEXTURE_IN_DICT"] = function()
    return true
end
N["GRAPHICS::SET_SCRIPT_GFX_DRAW_ORDER"] = function() end
N["GRAPHICS::_DRAW_SCRIPT_SPRITE_WITH_UV"] = function(key, hash, _x, _y, w, h)
    assert(type(key) == "string" and w >= 0 and h >= 0, "sprite arguments")
    W.sprites[W.render_id] = (W.sprites[W.render_id] or 0) + 1
    W.keys_drawn[key] = hash
end
local BY_HASH: { [string]: string } = {
    ["0x9F47B86CD5A28148"] = "GRAPHICS::_DRAW_SCRIPT_SPRITE_WITH_UV",
    ["0x42128CC45D5AE796"] = "GRAPHICS::_IS_TEXTURE_IN_DICT",
    ["0xE374C7EB303387C6"] = "GRAPHICS::SET_SCRIPT_GFX_DRAW_ORDER",
    ["0x030EFF3E882056A7"] = "MISC::GET_FRAME_COUNT",
    ["0x6A8DA5B50C5DE432"] = "PAD::IS_CONTROL_PRESSED",
    ["0xF863094301664992"] = "PAD::DISABLE_CONTROL_ACTION",
    ["0x6471F11FF69D8A77"] = "PLAYER::PLAYER_PED_ID",
    ["0xD72A98A81AAF321E"] = "HUD::SET_TEXT_RENDER_ID",
    ["0x92C93F43E72CA7D7"] = "HUD::GET_DEFAULT_SCRIPT_RENDERTARGET_RENDER_ID",
    ["0x1C97BB4B57671734"] = "GRAPHICS::_ALLOCATE_RENDER_TARGET",
    ["0xB349B42239365CDF"] = "GRAPHICS::_DEALLOCATE_RENDER_TARGET",
    ["0x8322B5196D98C143"] = "GRAPHICS::_UPDATE_RENDER_TARGET_ON_ENTITY",
    ["0x05DB53CE80F94EE6"] = "HUD::_GET_ENTITY_RENDER_TARGET_ID",
    ["0x3374F13934AF2850"] = "GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD",
    ["0xB7AE79EB148BBA50"] = "GRAPHICS::GET_ACTUAL_SCREEN_RESOLUTION",
    ["0x4F1ED7B7E7660CD7"] = "ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS",
    ["0x397CA033246E825A"] = "LOCALIZATION::GET_CURRENT_LANGUAGE",
}
local function native_call(name: string, sig: string, ...: any): ...any
    assert(type(sig) == "string" and string.find(sig, "->", 1, true), "signature for " .. name)
    name = BY_HASH[name] or name
    local f = N[name]
    if f == nil then
        table.insert(W.unknown, name)
        error("unknown native " .. name)
    end
    return f(...)
end

local function world_reset()
    W = {
        phone_open = false, launches = 0, adds = {} :: { any }, removed = 0,
        pad = {} :: { [string]: boolean }, keys = {} :: { [number]: boolean }, controls = {} :: { [number]: boolean },
        disabled = {} :: { [number]: boolean }, axis = {} :: { [string]: number }, pad_connected = true,
        rts = 0, rt_on = 3, render_id = 0, sprites = {} :: { [number]: number }, keys_drawn = {} :: { [string]: number },
        frame_no = 100, unknown = {} :: { string }, logs = {} :: { string }, frame = {} :: { string },
        counts = {} :: { number }, lang = joaat("de"), bus = {} :: { [string]: { any } }, bus_sent = {} :: { any },
    }
end
world_reset()

local function make_vise(): any
    local v: any = { ticks = {}, unloads = {} }
    v.log = function(msg)
        table.insert(W.logs, msg)
    end
    v.joaat = joaat
    v.test = {
        text = function(s)
            table.insert(W.frame, s)
        end,
        count = function(n)
            table.insert(W.counts, n)
        end,
    }
    v.on_tick = function(f)
        table.insert(v.ticks, f)
    end
    v.on_unload = function(f)
        table.insert(v.unloads, f)
    end
    v.native = {
        available = function()
            return true
        end,
        handle_valid = function(h)
            return type(h) == "string" and #h == 16 and h ~= NO_HANDLE
        end,
        call = native_call,
    }
    v.events = {
        on = function(name, f)
            W.bus[name] = W.bus[name] or {}
            table.insert(W.bus[name], f)
            return #W.bus[name]
        end,
        emit = function(name, payload)
            table.insert(W.bus_sent, { name = name, payload = deep_copy(payload) })
            return 0
        end,
    }
    v.input = {
        is_key_down = function(k)
            return W.keys[k] == true
        end,
        pad_is_down = function(b)
            return W.pad[b] == true
        end,
        pad_axis = function(name)
            return W.axis[name] or 0
        end,
        pad_connected = function()
            return W.pad_connected
        end,
    }
    v.ui = {
        available = function()
            return true
        end,
        on_hud = function() end,
        viewport_size = function()
            return 1920, 1080
        end,
        measure_text = function(s)
            return #s * 7, 14
        end,
        draw_rect = function() end,
        draw_text = function() end,
    }
    v.gameui = {
        available = function()
            return true
        end,
        status = function()
            return "ok"
        end,
        picture_load = function(path, name)
            if name == "vise_phone_folder_icon" and path == "lib/vise_phone_folder_icon.png" then
                return "0x00000000F01DE401"
            end
            if name == "vise_ui_kit_atlas" then
                return "0x00000000ABCD1234"
            end
            return nil, "no picture in the test"
        end,
        game_atlas = function()
            return nil, "building"
        end,
        texture_set = function()
            return true
        end,
        phone = {
            app_add = function(name, label, icon)
                if type(icon) ~= "string" then
                    return false, "invalid_arg"
                end
                table.insert(W.adds, { name = name, label = label, icon = icon })
                return 0x4C415001
            end,
            app_remove = function()
                W.removed += 1
                return true
            end,
            app_poll = function()
                local n = W.launches
                W.launches = 0
                return if n > 0 then 0x4C415001 else 0
            end,
            is_open = function()
                return W.phone_open
            end,
        },
    }
    return v
end

local LIB_DIRS = { "scripts\\lib\\", "..\\vise-trailer\\tests\\lib\\" }
local vm: any
local function load_vm(no_bus: boolean?)
    local v = make_vise()
    if no_bus then
        v.events = nil
    end
    local env = setmetatable({ vise = v }, { __index = function(_, k)
        if k == "utf8" then
            return nil -- as in VISE
        end
        return (_G :: any)[k]
    end })
    local modules = {}
    env.require = function(name: string)
        if modules[name] == nil then
            local chunk = nil
            for _, dir in LIB_DIRS do
                local ok, c = pcall(__load_script, dir .. name .. ".luau", env)
                if ok then
                    chunk = c
                    break
                end
            end
            assert(chunk, "module not found: " .. name)
            modules[name] = chunk()
        end
        return modules[name]
    end
    __load_script("scripts\\vise_phone_folder.luau", env)()
    vm = v
end

local function tick(n: number?, dt: number?)
    for _ = 1, n or 1 do
        W.frame = {}
        W.disabled = {}
        W.sprites = {}
        W.frame_no += 1
        for _, f in vm.ticks do
            f(dt or 0.05)
        end
    end
end
local function seconds(s: number)
    tick(math.ceil(s / 0.05))
end
local function shown(s: string): boolean
    for _, t in W.frame do
        if t == s then
            return true
        end
    end
    return false
end
local function logged(s: string): boolean
    for _, l in W.logs do
        if string.find(l, s, 1, true) then
            return true
        end
    end
    return false
end
local function sent(name: string): any
    local last = nil
    for _, m in W.bus_sent do
        if m.name == name then
            last = m
        end
    end
    return last
end
local function bus_send(name: string, payload: any)
    for _, f in W.bus[name] or {} do
        f(deep_copy(payload))
    end
end
local function pad(b: string)
    W.pad[b] = true
    tick(1)
    W.pad[b] = false
    tick(2)
end
local function max_count(): number
    local m = 0
    for _, n in W.counts do
        m = math.max(m, n)
    end
    return m
end
local function choose_icon()
    W.phone_open = true
    tick(2)
    W.launches = 1
    tick(6) -- a few frames into the render target, then it is on the phone
end

local LIST = {
    folder = true,
    apps = {
        { id = 0x46440001, name = "vise_trailer", label = "Trailer Hoes", icon = "0x0000000000000022",
            picture = "vise_trailer_icon", locked = false },
        { id = 0x46440002, name = "vise_stance", label = "Stance", icon = "0x0000000000000033",
            picture = "vise_stance_icon", locked = false },
        { id = 0x46440003, name = "other", label = "Other", icon = "0x0000000000000044", picture = "", locked = false },
    },
}

print("== 1 the icon and the plugin")
load_vm()
tick(2)
check(#W.adds == 1 and W.adds[1].name == "vise_phone_folder" and W.adds[1].label == "Apps"
    and W.adds[1].icon == "0x00000000F01DE401", "the folder's icon goes on the phone, by the name the plugin knows")
check(sent("vise-phone-folder:ask") ~= nil, "it asks the plugin for the apps")
bus_send("vise-phone-folder:apps", LIST)
check(logged("3 app(s) in the folder: Trailer Hoes, Stance, Other"), "the plugin's list is logged")

print("== 2 the folder on the phone")
choose_icon()
check(shown("Apps") and shown("Trailer Hoes") and shown("Stance") and shown("Other"), "the folder with the apps' names")
check(W.rt_on == 5 and (W.sprites[5] or 0) > 0, "drawn on the phone's own display")
check(W.keys_drawn["0x0000000000000022"] == joaat("vise_trailer_icon") and W.keys_drawn["0x0000000000000033"] ~= nil,
    "the apps' own icons, drawn by their pictures' names")
check(shown("O"), "an app without a picture: its first letter")
check(max_count() > 0 and max_count() <= 360, "within the kit's pieces in a frame: " .. max_count())

print("== 3 choosing and opening")
W.bus_sent = {}
pad("DPAD_RIGHT")
pad("A")
local open = sent("vise-phone-folder:open")
check(open ~= nil and open.payload.id == 0x46440002, "A on the second app: the plugin is told to open it")
check(shown("Apps") and W.rt_on == 5, "0.1.1: the folder stays on the phone's display until the app has it (no home screen between)")
W.rt_on = 9 -- the app asks for the same display: the game shows the phone's own (9) until the app has put it on
tick()
check(not shown("Apps") and W.rt_on == 9 and W.rts == 1 and logged("the app asked for the phone's display"),
    "0.1.5: the app asked for the display: the folder is gone and leaves it to the app")
W.rt_on = 5 -- the app puts it on
tick(60)
check(W.rt_on == 5 and not shown("Apps") and (W.sprites[9] or 0) == 0, "0.1.5: nothing drawn while the app is open")
W.rt_on = 3 -- the app closes and gives the phone its own back
W.rts -= 1 -- (and lets its own go)
tick()
check(W.rt_on == 3 and W.rts == 0, "0.1.5: the folder does not touch the phone's display after")
check(logged("opens Stance"), "logged")

print("== 4 moving round the grid")
choose_icon()
check(shown("Stance"), "(it remembers the app chosen last: Stance)")
pad("DPAD_LEFT")
pad("DPAD_LEFT") -- from the first: round to the last
W.bus_sent = {}
pad("A")
open = sent("vise-phone-folder:open")
check(open ~= nil and open.payload.id == 0x46440003, "left from the first app goes round to the last")
choose_icon()
pad("DPAD_DOWN") -- one row of three: stays
pad("DPAD_UP")
W.bus_sent = {}
pad("A")
open = sent("vise-phone-folder:open")
check(open ~= nil and open.payload.id == 0x46440003, "up and down in one row keep the choice")
tick(40) -- an app that never takes the phone's display
check(not shown("Apps") and W.rt_on == 3 and W.rts == 0, "0.1.1: an app that draws over the phone: the folder goes after 1.5 s")

print("== 5 B closes, the phone put away closes")
choose_icon()
W.bus_sent = {}
pad("B")
check(not shown("Apps") and sent("vise-phone-folder:open") == nil, "B closes the folder, nothing opened")
choose_icon()
W.phone_open = false
tick(2)
check(not shown("Apps") and W.rts == 0, "the phone put away: the folder closes")

print("== 6 an empty folder, other languages")
bus_send("vise-phone-folder:apps", { folder = true, apps = {} })
choose_icon()
check(shown("Keine Apps"), "no app: it says so")
pad("A")
check(shown("Keine Apps"), "A does nothing then")
pad("B")
W.lang = joaat("en")
seconds(6)
choose_icon()
check(shown("No apps") and shown("Apps"), "in English")
pad("B")
W.lang = joaat("pl")
seconds(6)
choose_icon()
check(shown("Brak aplikacji") and shown("Aplikacje"), "in Polish")
pad("B")

print("== 7 a broken list, no plugin, no bus")
bus_send("vise-phone-folder:apps", { apps = { { id = "x" }, 5, { id = 9, label = "Ok" } } })
choose_icon()
check(shown("Ok") and not shown("Trailer Hoes"), "only the entries that make sense")
pad("B")
for _, f in vm.unloads do
    f("reload")
end
check(W.removed == 1, "unloading takes the icon off the phone")
world_reset()
load_vm()
seconds(25)
check(logged("no answer from the plugin"), "no plugin: logged once")
world_reset()
load_vm(true)
tick(5)
check(logged("no event bus"), "no event bus: logged")
check(#W.unknown == 0, "every native is one the fakes know: " .. table.concat(W.unknown, ", "))

print(string.format("%d passed, %d failed", passed, failed))
if failed > 0 then
    error("folder tests failed")
end
