--!strict
-- vise-apps: the phone folder. One icon on the phone for every mod app; the plugin
-- plugins/vise-phone-folder.asi keeps the other apps' icons in it (the apps are not changed).
-- The folder itself is scripts/lib/vise_phone_folder_app.luau.
local ok, Folder = pcall(require, "@/vise_phone_folder_app")
if not ok or type(Folder) ~= "table" then
    vise.log("vise_phone_folder: scripts/lib/vise_phone_folder_app.luau is missing or broken: " .. tostring(Folder))
    return
end
local folder = Folder.new()
vise.on_tick(function(dt: number)
    folder.tick(dt)
end)
if type((vise :: any).on_unload) == "function" then
    (vise :: any).on_unload(function(reason: string)
        folder.unload(reason)
    end)
end
