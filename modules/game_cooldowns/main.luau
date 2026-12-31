--!strict
-- The bar above the console with what you can't use yet: the four groups of spells, and each spell that you have cast. The page is
-- cooldowns.rml. Its times come from the server, 10.98's; an older version has no bar.

local interface: any = modules.require("game_interface")
local spells = require("spells")

local HEIGHT = 30
local SIDE = 20 -- of a picture, and the width of a full time
local OFTEN = 100 -- milliseconds
local GROUPS = { "Attack", "Healing", "Support", "Special" }

type Shown = { text: string, left: string, top: string, width: string }

local data = ui.data({ groups = {}, spells = {} })
local timer: Connection? = nil
local isShown = false
local told = "" -- what the page has

local function widthOf(its: Cooldown?): number
	return if its and its.length > 0 then math.clamp(math.ceil(its.left * SIDE / its.length), 0, SIDE) else 0
end

local function refresh()
	local all = if game.isInside then player.cooldowns() else {}
	local ofGroups: { [number]: Cooldown } = {}
	local row: { Shown } = {}
	local now = {}
	for _, its in all do
		local spell = spells[its.number]
		if its.isGroup then
			ofGroups[its.number] = its
		elseif spell and its.left > 0 then
			local width = widthOf(its)
			table.insert(row, {
				text = `{spell.name} ({its.length // 1000} sec. cooldown)`,
				left = `{-spell.column * SIDE}px`, top = `{-spell.row * SIDE}px`, width = `{width}px`,
			})
			table.insert(now, `{its.number}:{width}:{its.length}`)
		end
	end
	local groups: { Shown } = {}
	for index, name in GROUPS do
		local width = widthOf(ofGroups[index])
		groups[index] = { text = name, left = `{(1 - index) * SIDE}px`, top = if width > 0 then "0px" else `{-SIDE}px`, width = `{width}px` }
		table.insert(now, tostring(width))
	end
	local what = table.concat(now, " ")
	if what ~= told then
		told = what
		data.groups, data.spells = groups, row
	end
	if #all == 0 and timer then
		timer:stop()
		timer = nil
	elseif #all > 0 and timer == nil and isShown then
		timer = timers.every(OFTEN, refresh)
	end
end

local function show()
	local isWanted = options.get("cooldownBar")
	if isWanted == isShown then
		return
	end
	isShown = isWanted
	local row = interface.showOverConsole(if isShown then HEIGHT else 0)
	row.text = ""
	if isShown then
		ui.load("cooldowns.rml", { parent = row, data = data })
		refresh()
	elseif timer then
		timer:stop()
		timer = nil
	end
end

if game.has("cooldowns") and interface.showOverConsole then
	told = "-"
	refresh()
	show()
	player.onCooldowns(function()
		if isShown then
			refresh()
		end
	end)
	game.onEnter(refresh)
	game.onLeave(refresh)
	options.onChange(function(name)
		if name == "cooldownBar" then
			show()
		end
	end)
end

return {}
