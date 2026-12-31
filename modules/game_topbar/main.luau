--!strict
-- The row over the whole width with the layout "modern" of a skin: the world, the way to the server and back, the pictures in a
-- second, your level and the way to the next one, your name and the time. The page is topbar.rml.

local interface: any = modules.require("game_interface")

local HEIGHT = 24
local FAIR, BAD = 150, 300 -- milliseconds

local data = ui.data({
	world = "", name = "", ping = "", quality = "", framerate = "", level = "", percent = 0, experienceText = "", clock = "",
})

local function grouped(value: number): string
	local text = string.format("%.0f", value)
	local first = (#text - 1) % 3 + 1
	return string.sub(text, 1, first) .. (string.gsub(string.sub(text, first + 1), "(%d%d%d)", ",%1"))
end

local function refreshLevel()
	if game.isInside then
		local perHour = player.experiencePerHour
		data.level, data.percent = `Level {player.level}`, math.clamp(player.levelPercent, 0, 100)
		data.experienceText = `{grouped(player.experience)} experience points` .. (if perHour > 0 then `, {grouped(perHour)} in an hour` else "")
	end
end

local function refresh()
	data.clock = os.date("%H:%M") :: string
	data.framerate = `{game.framerate} FPS`
	if game.isInside then
		local ping = game.ping
		data.ping = if ping then `{ping} ms` else "? ms"
		data.quality = if ping == nil then "" elseif ping < FAIR then "good" elseif ping < BAD then "fair" else "bad"
		data.world, data.name = game.world, player.name
		refreshLevel() -- the points in an hour change by themselves
	end
end

-- Another screen may have no place for it.
if client.layout == "modern" and interface.showTop then
	ui.load("topbar.rml", { parent = interface.showTop(HEIGHT), data = data })
	refresh()
	timers.every(1000, refresh)
	player.onLevel(refreshLevel)
	player.onExperience(refreshLevel)
	game.onEnter(refresh)
end

return {}
