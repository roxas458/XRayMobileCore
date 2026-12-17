-- Oblivion Lost Remake: fallbacks for engine script API that the mod's own engine provides and this port
-- does not implement natively yet. Loaded by the script exporter (olr_xvars.cpp); anything defined natively
-- wins because every definition is guarded.

-- Object that swallows every method call (used where the mod expects an engine UI/camera object).
local null_mt = {}
local null_obj
-- the base library is not open yet while the engine registers its exports: build the object on first use
local function null_object()
	if not null_obj then
		null_mt.__index = function(_, _) return function() return null_obj end end
		null_obj = setmetatable({}, null_mt)
	end
	return null_obj
end

if not texture_find then texture_find = function(_) return nil end end
if not texture_create then texture_create = function(_) return nil end end
if not texture_delete then texture_delete = function(_) end end
if not texture_unload then texture_unload = function(_) end end
if not texture_get_name then texture_get_name = function(_) return "" end end
if not texture_set_name then texture_set_name = function(_, _) end end
if not texture_from_object then texture_from_object = function(_, _) return nil end end
if not texture_from_visual then texture_from_visual = function(_, _) return nil end end
if not texture_to_object then texture_to_object = function(_, _) end end
if not texture_to_visual then texture_to_visual = function(_, _) end end
if not engine_object then engine_object = function(_) return nil end end
if not actor_camera then actor_camera = function(_) return nil end end
if not get_main_window then get_main_window = function() return null_object() end end
if not get_application then get_application = function() return null_object() end end
if not get_resource_manager then get_resource_manager = function() return null_object() end end
if not setup_game_icon then setup_game_icon = function(...) end end
if not find_effector_zi then find_effector_zi = function(...) return nil end end
if not switch_zoom_osc then switch_zoom_osc = function(...) end end
if not get_global_fov then get_global_fov = function() return 67 end end
if not set_global_fov then set_global_fov = function(...) end end
if not get_hud_fov then get_hud_fov = function() return 0.45 end end
if not set_hud_fov then set_hud_fov = function(...) end end

if not get_actor_obj then get_actor_obj = function() return level.object_by_id(0) end end

-- "ui" namespace of the mod's engine: access to the open game windows (not available natively yet).
if not ui then
	ui = {}
	function ui.get_inventory_wnd() return null_object() end
	function ui.get_trade_wnd() return null_object() end
	function ui.get_car_body_wnd() return null_object() end
	function ui.get_pda_wnd() return null_object() end
	function ui.get_talk_wnd() return null_object() end
	function ui.stop_dialog() end
end

-- LuaJIT's table length differs from the PUC Lua 5.1 the mod was written for (e.g. sparse tables built with
-- explicit [k]= keys such as the ammos table of trick_sr.script). Emulate PUC's border search for table.getn.
if table and table.getn then
	table.getn = function(t)
		if type(t) ~= "table" then return 0 end
		local i, j = 0, 1
		while t[j] ~= nil do
			i = j
			j = j * 2
			if j > 2147483647 then break end
		end
		while j - i > 1 do
			local m = math.floor((i + j) / 2)
			if t[m] == nil then j = m else i = m end
		end
		return i
	end
end

-- The port's options scripts (ui_mm_opt_mobile) lay their rows out per game; this is the Oblivion Lost Remake check.
if not is_olr then is_olr = function() return true end end
