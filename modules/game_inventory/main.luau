--!strict
-- The row of the panel with what you wear, your states and the combat controls, large or small, as the client's own ones showed it. The
-- pages are inventory.rml and small.rml. The client knows what the mouse does with an item: it takes and drops, uses and looks at what
-- has the attribute "slot", here "head" and the other nine, and "any" for any free place.

local interface: any = modules.require("game_interface")

local NAME = "inventory" -- the client's for this row

type Slot = "head" | "neck" | "back" | "body" | "right" | "left" | "legs" | "feet" | "finger" | "ammo"
local SLOTS: { { name: Slot, left: number, top: number } } = {
	{ name = "head", left = 45, top = 4 },
	{ name = "neck", left = 8, top = 18 },
	{ name = "back", left = 82, top = 18 },
	{ name = "body", left = 45, top = 41 },
	{ name = "right", left = 82, top = 55 },
	{ name = "left", left = 8, top = 55 },
	{ name = "legs", left = 45, top = 78 },
	{ name = "feet", left = 45, top = 115 },
	{ name = "finger", left = 8, top = 92 },
	{ name = "ammo", left = 82, top = 92 },
}

-- The first versions have no soul points: there the states are in that box, and the row is lower.
local hasBox = not game.has("soul")
local LARGE = if hasBox then 155 else 170
local SMALL = if hasBox then 49 else 64

local isSmall = false
local data = ui.data({
	slots = {}, states = {}, capacity = 0, soul = 0, hasBox = hasBox, hasQuests = game.has("quests"),
	informationHelp = if game.has("quests") then "information" else "combat", attack = "", isChasing = false, isSecure = true, secureText = "",
})

-- ---- What you wear ----

local function refreshSlots()
	if not game.isInside then
		return -- the last ones stay, behind the box that says why
	end
	local slots = {}
	for index, its in SLOTS do
		local item = player.equipment(its.name)
		slots[index] = {
			name = its.name, left = its.left, top = its.top, empty = `skin(empty-{its.name})`,
			id = if item then item.id else 0, count = if item then item.data else 0,
		}
	end
	data.slots = slots
end

local function refreshAmounts()
	if game.isInside then
		data.capacity = player.capacity
		if not hasBox then
			data.soul = player.soul
		end
	end
end

-- ---- The states ----

-- The box has up to three in one row, four in two rows of two, and more in rows of three, all of it centred.
local function placeInBox(index: number, count: number): (number, number)
	local rows = if count < 4 then 1 else 2
	local each = if count < 4 then count elseif count == 4 then 2 else 3
	local row = index // each
	local inRow = if row == rows - 1 then count - row * each else each
	return 1 + (32 - 9 * inRow) // 2 + 9 * (index % each), 1 + (19 - 9 * rows) // 2 + 9 * row
end

local function refreshStates()
	if not game.isInside then
		return
	end
	local all = player.states()
	local count = math.min(#all, if hasBox then 6 elseif isSmall then 9 else 10)
	local states = {}
	for index = 1, count do
		local left, top = 2 + 10 * (index - 1), 2
		if hasBox then
			left, top = placeInBox(index - 1, count)
		end
		states[index] = { text = all[index].text, picture = `skin(state-{all[index].icon})`, left = left, top = top }
	end
	data.states = states
end

-- ---- The combat controls ----

local function refreshModes()
	if game.isInside then
		local modes = player.fightModes()
		data.attack, data.isChasing, data.isSecure = modes.attack, modes.isChasing, modes.isSecure
		data.secureText = if modes.isSecure then "You cannot attack unmarked characters" else "You can attack any character"
	end
end

local actions = {
	fight = function(attack: "offensive" | "balanced" | "defensive")
		local modes = player.fightModes()
		act.setFightModes(attack, modes.isChasing, modes.isSecure)
	end,
	chase = function(isChasing: boolean)
		local modes = player.fightModes()
		act.setFightModes(modes.attack, isChasing, modes.isSecure)
	end,
	secure = function()
		local modes = player.fightModes()
		act.setFightModes(modes.attack, modes.isChasing, not modes.isSecure)
	end,
	stop = function()
		act.stop()
	end,
	run = function(command: "quests" | "options" | "help")
		client.run(command)
	end,
	resize = function(size: "small" | "large")
		client.press(NAME, size) -- the client keeps it, and opens the row anew
	end,
}

-- ---- The row ----

local function refresh()
	refreshSlots()
	refreshAmounts()
	refreshStates()
	refreshModes()
end

local row: { setHeight: (height: number) -> (), remove: () -> () }? = nil -- while the game is open

-- Another screen may have no place for it.
if interface.addPanelRow then
	client.claim(NAME, function(isOpen, place)
		if row then
			row.remove()
			row = nil
		end
		if isOpen then
			isSmall = place ~= nil and place.isMinimized == true
			refresh()
			local element = ui.load(if isSmall then "small.rml" else "inventory.rml", { parent = interface.panelRows, data = data, actions = actions })
			row = interface.addPanelRow({ name = NAME, element = element, height = if isSmall then SMALL else LARGE })
		end
	end)
	player.onEquipment(refreshSlots)
	player.onCapacity(refreshAmounts)
	if not hasBox then
		player.onSoul(refreshAmounts)
	end
	player.onStates(refreshStates)
	player.onFightModes(refreshModes)
	game.onEnter(refresh)
else
	print("this screen has no place for the inventory: it gives no addPanelRow")
end

return {}
