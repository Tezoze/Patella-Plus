--!strict
-- The Battle window: the creatures around the player, as the client's own one showed them. The page is battle.rml; here is what
-- stands in its rows, and what a click on one does. Another module can hide some with setFilter; for a list of your own copy this one.

local corelib = modules.require("corelib")
local interface = modules.require("game_interface")

local NAME = "battle" -- the client's for this window
local ROW = 22 -- its height
local LEAST = 38 -- the height of a scroll bar
local NAME_LEFT, NAME_WIDTH = 23, 110
local HAS_MARKS_RIGHT = game.has("details") -- 10.98: they stand at the end of the row, and the name gets what they leave
local ROOM = 122 -- for both, there
local MARK = 13 -- from one mark to the next, and to the name
local HEALTH = 120 -- the length of a full bar

type Mark = { picture: string, left: number, blinks: boolean }
type Row = {
	id: string,
	name: string, tooltip: string, left: number,
	marks: { Mark },
	isAttacked: boolean, isFollowed: boolean,
	length: number, color: string,
}

local data = ui.data({ rows = {}, height = 0, hasLargeMarks = game.has("details") })
local shown: { Row } = {} -- as the page has it
local list: Element? = nil -- while the window is open
local window: any = nil
local isKnown = game.isInside -- outside of the game there are no creatures
type Filter = (creature: Creature) -> boolean
local filter: Filter? = nil

-- ---- What stands in a row ----

-- Up to these percents.
local COLORS = { { 3, "#600000" }, { 9, "#c00000" }, { 29, "#c03030" }, { 59, "#c0c000" }, { 94, "#60c060" } }

local function healthColor(percent: number): string
	for _, its in COLORS :: { { any } } do
		if percent <= its[1] then
			return its[2]
		end
	end
	return "#00c000"
end

-- They are measured once: in a fight the rows are made many times a second.
local fits: { [string]: { string } } = {} -- by the width and the name
local numberOfFits = 0

local function fit(name: string, width: number): (string, string)
	local key = `{width} {name}`
	local its = fits[key]
	if its == nil then
		if numberOfFits == 500 then
			fits, numberOfFits = {}, 0
		end
		its = if list then { corelib.shortened(list, name, width) } else { name, "" }
		fits[key] = its
		numberOfFits += 1
	end
	return its[1], its[2]
end

local function rowOf(creature: Creature, target: Creature?, following: Creature?): Row
	local marks: { Mark } = {}
	local function add(kind: string, number: number, blinks: boolean)
		if number > 0 then
			table.insert(marks, { picture = `skin({kind}-{number})`, left = NAME_LEFT + #marks * MARK, blinks = blinks })
		end
	end
	if HAS_MARKS_RIGHT then
		add("summon", creature.summon, false)
		if creature.hasHelpers then
			table.insert(marks, { picture = "skin(helpers)", left = 0, blinks = false })
		end
		add("emblem", creature.emblem, false)
		add("shield", creature.shield, creature.shieldBlinks)
		add("skull", creature.skull, creature.skullBlinks)
		for index, mark in marks do
			mark.left = NAME_LEFT + ROOM - (#marks - index + 1) * MARK + 2
		end
	else
		add("shield", creature.shield, creature.shieldBlinks)
		add("skull", creature.skull, creature.skullBlinks)
		add("emblem", creature.emblem, false)
	end
	local name, tooltip = fit(creature.name, if HAS_MARKS_RIGHT then ROOM - 2 - #marks * MARK else NAME_WIDTH)
	return {
		id = string.format("%d", creature.id), -- all its digits
		name = name, tooltip = tooltip, left = if HAS_MARKS_RIGHT then NAME_LEFT else NAME_LEFT + #marks * MARK,
		marks = marks,
		isAttacked = creature == target, isFollowed = creature == following,
		length = creature.healthPercent * HEALTH // 100, color = healthColor(creature.healthPercent),
	}
end

local function isSame(one: any, other: any): boolean
	if type(one) ~= "table" or type(other) ~= "table" then
		return one == other
	elseif #one ~= #other then
		return false
	end
	for name, value in one do
		if not isSame(value, other[name]) then
			return false
		end
	end
	return true
end

-- ---- The marks that blink ----

-- Only while there is one the client is asked for its state.
local blinking: Connection? = nil

local function setBlinking(isOn: boolean)
	local its = list
	if isOn == (blinking ~= nil) or its == nil then
		return
	elseif blinking then
		blinking:stop()
		blinking = nil
		if its:isThere() then -- not when the window closes
			its:setClass("without-blinking", false)
		end
	else
		blinking = client.onBlink(function(areShown)
			its:setClass("without-blinking", not areShown)
		end)
	end
end

-- ---- The list ----

local refresh: () -> ()

local opening: (() -> ())? = nil -- opens the window, while it isn't complete
local rest: Connection? = nil -- the timer for what a filter that takes too long leaves undone

local function finished()
	if rest then
		rest:stop()
		rest = nil
	end
end

-- The creatures that the filter lets through. One that fails isn't asked again: at each change it would make the same mistake,
-- and too many of them end all modules. Then all creatures are listed.
local function listed(): { Creature }
	local all, its = creatures.opponents(), filter
	if its == nil then
		return all
	end
	filter = nil -- until it has gone well
	if rest == nil then
		-- One that takes too long ends this call, too. There may be too many timers already: then the next change does the rest.
		local isSet, timer = pcall(timers.after, 50, function()
			rest = nil
			if filter == its then -- not one that has come since
				filter = nil
			end
			local again = opening
			if again then
				again()
			else
				refresh()
			end
		end)
		rest = if isSet then timer else nil
	end
	local result = {}
	for _, creature in all do
		-- nil: it has made a mistake, which is told as its module's; or it gives nothing, and then it does so again.
		local isListed: any = modules.call(its, creature)
		if type(isListed) ~= "boolean" then
			if isListed ~= nil or pcall(its, creature) then
				print("the filter gives neither true nor false: all creatures are listed")
			end
			return all
		elseif isListed then
			table.insert(result, creature)
		end
	end
	filter = its
	return result
end

-- It is told of several changes in one turn, but the page is only touched where a row is another.
function refresh()
	if list == nil or not isKnown then
		if opening == nil then
			finished() -- else the timer still has to open the window
		end
		return
	end
	local target, following = player.target, player.following
	local rows: { Row } = {}
	local blinks = false
	for _, creature in listed() do
		table.insert(rows, rowOf(creature, target, following))
		blinks = blinks or creature.shieldBlinks or creature.skullBlinks
	end
	if not isSame(rows, shown) then
		data.rows = rows
		data.height = #rows * ROW + 1
		shown = rows
	end
	setBlinking(blinks)
	finished()
end

-- ---- What a click does ----

local function creatureOf(id: string): Creature?
	return if isKnown then creatures.get(tonumber(id) :: number) else nil -- it may have gone just now
end

local function attack(creature: Creature)
	if creature == player.target then
		act.stopAttack()
	else
		act.attack(creature)
	end
end

local function openMenu(creature: Creature)
	local isOpened, problem = pcall(ui.creatureMenu, creature)
	if not isOpened and not string.find(tostring(problem), "another menu or dialog is open", 1, true) then
		error(problem, 0)
	end
end

local actions = {
	leftClick = function(id: string, shift: boolean, alt: boolean, control: boolean)
		local creature = creatureOf(id)
		if creature == nil then
			return
		elseif shift and not alt then
			act.lookAt(creature)
		elseif control and not alt then
			openMenu(creature)
		else
			attack(creature)
		end
	end,
	rightClick = function(id: string, shift: boolean, alt: boolean)
		local creature = creatureOf(id)
		if creature == nil then
			return
		elseif alt then
			attack(creature)
		elseif shift then
			act.lookAt(creature)
		else
			openMenu(creature)
		end
	end,
	bothClick = function(id: string)
		local creature = creatureOf(id)
		if creature then
			act.lookAt(creature)
		end
	end,
}

-- ---- The window ----

local connections: { Connection } = {} -- while it is open

local function open(place: Place?)
	if window or not pcall(client.setOpen, NAME, true) then
		opening = nil
		return -- the game is over already
	end
	opening = function()
		if window then
			window:close()
		end
		open(place)
	end
	local number = if isKnown then #listed() else 0
	shown, data.rows, data.height = {}, {}, 1
	window = corelib.window({
		id = NAME, title = "Battle", icon = "icon-battle",
		file = "battle.rml", data = data, actions = actions,
		height = if place and place.height then place.height else number * ROW + 1, minHeight = LEAST,
		canFloat = options.get("floatingWindows"),
	})
	window:onClose(function()
		setBlinking(false)
		for _, connection in connections do
			connection:stop()
		end
		connections, window, list, opening = {}, nil, nil, nil
		client.setOpen(NAME, false)
	end)
	local its = window.content:find("list") :: Element
	list = its
	-- Before it has a size no text has a width.
	table.insert(connections, its:on("resize", function()
		fits, numberOfFits = {}, 0
		refresh()
	end))
	for _, event in { creatures.onChange, player.onTarget, player.onFollowing } :: { any } do
		table.insert(connections, event(refresh))
	end
	(interface.showWindow or corelib.showAlone)(window, place)
	opening = nil
	refresh() -- last: a filter that takes too long ends this call, and the window is complete
end

client.claim(NAME, function(isOpen, place)
	if isOpen then
		open(place)
	elseif window then
		window:close()
	elseif opening then -- it is still to come
		opening = nil
		client.setOpen(NAME, false)
	end
end)

game.onEnter(function()
	isKnown = true
	refresh()
end)
-- A window that is open when the game ends keeps its rows, behind the box that says why.
game.onLeave(function()
	isKnown = false
end)

return {
	-- Only the creatures for which filter gives true are listed; nil: all of them again. It must give true or false: with anything
	-- else, a mistake in it or when it takes too long, it is dropped, and all are listed.
	setFilter = function(its: Filter?)
		if its ~= nil and type(its) ~= "function" then
			error("filter must be a function or nil", 2)
		end
		filter = its
		modules.call(refresh) -- as this module's own: its timer and its connections are
	end,
}
