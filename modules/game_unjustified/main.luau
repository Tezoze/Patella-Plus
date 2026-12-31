--!strict
-- The window of 10.98 with the unjustified kills: how near each of three times is to the next skull, and how long the player has one.
-- Its button is in the panel.

local corelib = modules.require("corelib")
local buttons: any = modules.require("game_buttons")
local interface: any = modules.require("game_interface")

if not game.has("store") then
	return {} -- an older server doesn't tell
end

local HEIGHT = 74
local GREEN, YELLOW, RED = "#00c000", "#c0c000", "#c00000"
local TIMES = { { field = "day", name = "24h", text = "24 hours" }, { field = "week", name = "7 days", text = "7 days" }, { field = "month", name = "30 days", text = "30 days" } }

local data = ui.data({ lines = {}, skull = "" })
local window: any = nil
local button: any = nil

local function refresh()
	if window == nil or not game.isInside then
		return -- what is shown stays, behind the box that says why
	end
	local details: any = player.details()
	local lines = {}
	for index, its in TIMES do
		local left: number = details[its.field .. "KillsLeft"]
		lines[index] = {
			name = its.name, percent = details[its.field .. "Kills"], left = tostring(left),
			color = if left <= 1 then RED elseif left <= 2 then YELLOW else GREEN,
			tooltip = `{left} unjustified {if left == 1 then "kill" else "kills"} left within {its.text} until the next skull`,
		}
	end
	data.lines = lines
	data.skull = if details.skullDays == 0 then "" else `Skull time: {details.skullDays} {if details.skullDays == 1 then "day" else "days"}`
end

local function toggle()
	if window then
		window:close()
		return
	end
	local its = corelib.window({
		id = "unjustified", title = "Unjustified Points", icon = "skull-4", file = "unjustified.rml", data = data,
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

button = buttons.add({ id = "unjustified", text = "Kills", tooltip = "Open unjustified points window", onClick = toggle })
player.onDetails(refresh)
game.onEnter(refresh)

return {}
