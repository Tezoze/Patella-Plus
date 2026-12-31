--!strict
-- The keys of the game screen. Change a key here, delete its line, or add one: "Ctrl+L", "Ctrl+Shift+L", "F5", "Shift+F5", "Ctrl+F5" or
-- "Escape". Without a line for them Ctrl+L and Ctrl+Q still log out, and Escape still stops.

local closers: { () -> boolean } = {} -- of what covers the game

local function escape()
	for _, close in closers do
		if close() then
			return
		end
	end
	act.stop()
end

type Hotkey = { key: string, label: string, act: () -> (), needs: ("quests" | "reportOffence")? }

local hotkeys: { Hotkey } = {
	{ key = "Ctrl+L", label = "Log out", act = function() client.run("logout") end },
	{ key = "Ctrl+Q", label = "Log out", act = function() client.run("logout") end },
	{ key = "Ctrl+G", label = "Change character", act = function() client.run("characterList") end },
	{ key = "Ctrl+S", label = "Skills window", act = function() client.toggle("skills") end },
	{ key = "Ctrl+B", label = "Battle window", act = function() client.toggle("battle") end },
	{ key = "Ctrl+P", label = "VIP window", act = function() client.toggle("vip") end },
	{ key = "Ctrl+Z", label = "Report a bug", act = function() client.run("bugReport") end },
	{ key = "Ctrl+R", label = "Report", act = function() client.run("report") end },
	{ key = "Ctrl+Y", label = "Rule violation", act = function() client.run("ruleViolation") end },
	{ key = "Ctrl+H", label = "Help mode", act = function() client.run("helpMode") end },
	{ key = "Ctrl+T", label = "Tutor channel", act = function() client.run("tutorChannel") end },
	{ key = "Ctrl+J", label = "Report an offence", act = function() client.run("reportOffence") end, needs = "reportOffence" },
	{ key = "Escape", label = "Stop", act = escape },
}

for _, its in hotkeys do
	-- Not every version of the game has these two.
	if its.needs == nil or game.has(its.needs) then
		keys.bind(its.key, its.label, its.act)
	end
end

return {
	-- For what covers the game, such as the full map: Escape calls close, and does nothing else where it gives back true: it was open.
	onEscape = function(close: () -> boolean)
		table.insert(closers, close)
	end,
}
