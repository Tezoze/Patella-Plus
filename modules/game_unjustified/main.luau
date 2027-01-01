--!strict
-- The window of 10.98 with the unjustified kills, as the client's own one showed it: how near each of three times is to the next skull,
-- and how long the player has one. Its button is in the panel.

local corelib = modules.require("corelib")
local buttons: any = modules.require("game_buttons")
local interface: any = modules.require("game_interface")

if not game.has("store") then
	return {} -- an older server doesn't tell
end

local HEIGHT = 52
local BAR = 69 -- the length of a full one
local RED_SKULL, BLACK_SKULL = 4, 5
local TIMES = { { field = "day", text = "24 hours" }, { field = "week", text = "7 days" }, { field = "month", text = "30 days" } }

local data = ui.data({ lines = {}, skull = "none", days = "" })
local window: any = nil
local button: any = nil

local function refresh()
	if window == nil or not game.isInside then
		return -- what is shown stays, behind the box that says why
	end
	local details: any = player.details()
	local own = player.states()
	local skull = 0
	for _, its in own do
		if its.icon == `skull-{RED_SKULL}` then
			skull = RED_SKULL
		elseif its.icon == `skull-{BLACK_SKULL}` then
			skull = BLACK_SKULL
		end
	end
	local lines = {}
	for index, its in TIMES do
		local left: number = details[its.field .. "KillsLeft"]
		lines[index] = {
			top = 4 + 17 * (index - 1), length = details[its.field .. "Kills"] * BAR // 100,
			picture = if left <= 1 then "skin(kills-last)" elseif left <= 2 then "skin(kills-few)" else "skin(kills-many)",
			skull = `skin(skull-{if skull == 0 then RED_SKULL else BLACK_SKULL})`,
			tooltip = `{left} unjustified {if left == 1 then "kill" else "kills"} left within {its.text} until the next skull`,
		}
	end
	data.lines = lines
	data.skull = if skull == 0 then "none" else `skin(skull-{skull})`
	data.days = if skull == 0 then "" else tostring(details.skullDays)
end

local function toggle()
	if window then
		window:close()
		return
	end
	local its = corelib.window({
		id = "unjustified", title = "Unjustified Points", icon = "icon-kills", file = "unjustified.rml", data = data,
		height = HEIGHT, minHeight = HEIGHT, maxHeight = HEIGHT, canFloat = options.get("floatingWindows"),
	})
	window = its
	its:onClose(function()
		window = nil
		button.setPressed(false)
	end)
	button.setPressed(true)
	interface.showWindow(its)
	refresh()
end

button = buttons.add({ id = "unjustified", text = "", tooltip = "Open unjustified points window", onClick = toggle })
player.onDetails(refresh)
player.onStates(refresh)
game.onEnter(refresh)

return {}
