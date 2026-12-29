--!strict
-- What is kept of the windows' places, for all characters: in which column a window is and between which others, where it floats,
-- and the order of the panel. A save, which starts all modules anew, finds everything as it was. At a login the bags are new
-- ones, and the heights are those that the client keeps; it keeps all of a mod's window, too, but not its column.

local corelib = modules.require("corelib")

local NAME = "places" -- in storage
local MOST = 100 -- windows of mods and modules that aren't open; and names of those in one column
local MANY = 400 -- more names than that no list has, unless the file is damaged
local LONGEST = 200 -- of a name

type Kept = {
	panel: { string },
	columns: { [string]: { string } }, -- the keys of the windows, from the top; with those that aren't open yet
	windows: { [string]: Place },
	closed: { string }, -- the keys of the mods' and modules' windows that aren't open, the oldest first: there may be new names for ever
}

-- The client opens these again by itself at a login, in the order in which they were.
local clients = { skills = true, battle = true, vip = true }
-- These the server opens. Each time they are new, but a save finds them where they were.
local passing = { trade = true, ["npc-trade"] = true }
local function isPassing(name: string): boolean
	return passing[name] or string.match(name, "^bag%-%d+$") ~= nil
end
-- And these, which are in the panel; what else is there other modules have added.
local fixed = { minimap = true, status = true, inventory = true, buttons = true }

local function isOfMod(key: string): boolean
	return string.sub(key, 1, 4) == "mod-"
end

-- A module makes it itself, and it is none of the client's: only this file knows where it was.
local function isOwn(key: string): boolean
	return string.sub(key, 1, 4) == "own-"
end

local function mayBeMany(key: string): boolean
	return isOfMod(key) or isOwn(key)
end

local function staysForNextGame(key: string): boolean
	return clients[key] == true or mayBeMany(key)
end

-- ---- What was kept: the file may have been changed by hand ----

local function tableOf(value: any): { [any]: any }
	return if type(value) == "table" then value else {}
end

local function isName(value: any): boolean
	return type(value) == "string" and #value <= LONGEST
end

local function namesOf(value: any): { string }
	local names: { string } = {}
	local count = 0
	for _, name in tableOf(value) do
		count += 1
		if count > MANY then
			break
		elseif isName(name) and not table.find(names, name) then
			table.insert(names, name)
		end
	end
	return names
end

local kinds: { [string]: string } = { x = "number", y = "number", width = "number", height = "number", isFloating = "boolean", isMinimized = "boolean", column = "string" }

local function placeOf(value: any): Place
	local place: any = {}
	for name, kind in kinds do
		local its = if type(value) == "table" then value[name] else nil
		if type(its) == kind and (kind ~= "number" or (its >= 0 and its <= 100000 and its % 1 == 0)) then
			place[name] = its
		end
	end
	return place
end

local function takeOut(kept: Kept, key: string, but: string?)
	for name, list in kept.columns do
		local index = table.find(list, key)
		if index and name ~= but then
			table.remove(list, index)
		end
	end
end

-- Those that have been closed for the longest time go.
local function trim(kept: Kept)
	while #kept.closed > MOST do
		local key = table.remove(kept.closed, 1) :: string
		kept.windows[key] = nil
		takeOut(kept, key)
	end
end

local function read(): Kept
	local its = tableOf(storage.getShared(NAME))
	local kept: Kept = { panel = namesOf(its.panel), columns = {}, windows = {}, closed = {} }
	local count = 0
	for key, place in tableOf(its.windows) do
		count += 1
		if count > MANY then
			break
		elseif isName(key) then
			kept.windows[key] = placeOf(place)
		end
	end
	for _, key in namesOf(its.closed) do
		if mayBeMany(key) and kept.windows[key] then
			table.insert(kept.closed, key)
		end
	end
	for key in kept.windows do
		if mayBeMany(key) and not table.find(kept.closed, key) then
			table.insert(kept.closed, key) -- it was open; if it still is, that is told soon
		end
	end
	count = 0
	for name, list in tableOf(its.columns) do
		count += 1
		if count > MOST then
			break
		elseif isName(name) then
			local names = {}
			for _, key in namesOf(list) do
				if kept.windows[key] or not mayBeMany(key) then
					table.insert(names, key)
				end
			end
			kept.columns[name] = names
		end
	end
	trim(kept)
	return kept
end

local kept = read()
local isLogin = false -- the game's window has come with a login, not with a save
local isOver = true -- it is gone
local keys: { [string]: string } = {} -- of the open windows, by name
local opened: { [string]: boolean } = {} -- which of the fixed ones have been there in this game
local gone: { [string]: boolean } = {} -- mods' windows that the client has closed; the next login finds them where they were

-- There may be no room for it, with all else that is kept. Then the next start doesn't know the places, but nothing fails.
local function save()
	pcall(storage.setShared, NAME, kept)
end

local function noteClosed(key: string, isClosed: boolean)
	local index = table.find(kept.closed, key)
	if index then
		table.remove(kept.closed, index)
	end
	if isClosed and kept.windows[key] then
		table.insert(kept.closed, key)
		trim(kept)
	end
end

-- ---- Lists ----

-- Those that are open, as they are now. One that isn't stays behind the one that it was behind.
local function merged(list: { string }, open: { string }): { string }
	local result, before = table.clone(open), nil :: string?
	for _, key in list do
		if not table.find(open, key) and #result < #open + MOST then
			table.insert(result, if before then (table.find(result, before) or #result) + 1 else 1, key)
		end
		before = key
	end
	return result
end

-- Where in open the one with this key belongs; nil: below the others.
local function indexIn(list: { string }, open: { string }, key: string): number?
	local rank = table.find(list, key)
	if rank then
		for index, other in open do
			if (table.find(list, other) or 0) > rank then
				return index
			end
		end
	end
	return nil
end

local function keysIn(column: string): { string }
	local open = {}
	for index, name in corelib.order(column) do
		open[index] = keys[name] or name
	end
	return open
end

-- Of a window that is closed: where it opens again.
local function whereOnly(key: string, place: Place): Place
	if isOwn(key) then
		return place
	elseif place.isFloating then
		return { isFloating = true, x = place.x, y = place.y, width = place.width } :: any
	end
	return { column = place.column } :: any
end

return {
	-- The key of a module's own window: under a name of the client's it is the same one.
	keyOf = function(name: string): string
		return if clients[name] or isPassing(name) then name else "own-" .. name
	end,

	-- The game's window is open, before any of its parts. isSaved: it was open already when the player saved a module.
	begin = function(isSaved: boolean)
		isLogin, isOver = not isSaved, false
		table.clear(gone)
		table.clear(opened)
		if isSaved then
			return
		end
		-- The client may have closed some of the mods' windows after the game's own.
		local open = {}
		for _, key in keys do
			open[key] = true
		end
		for key in kept.windows do
			if mayBeMany(key) and not open[key] and not table.find(kept.closed, key) then
				table.insert(kept.closed, key)
			end
		end
		trim(kept)
		for _, list in kept.columns do
			for index = #list, 1, -1 do
				if not staysForNextGame(list[index]) then
					table.remove(list, index)
				end
			end
		end
		for key, place in kept.windows do
			kept.windows[key] = if staysForNextGame(key) then whereOnly(key, place) else nil
		end
		save()
	end,

	-- It is gone, and all that was in it goes, too. That changes no places.
	finish = function()
		isOver = true
	end,

	-- ---- The windows ----

	of = function(part: Part): Place
		keys[part.name] = part.key
		noteClosed(part.key, false)
		local place: any = table.clone(kept.windows[part.key] or {} :: any)
		for name, value in part.place or {} :: any do
			place[name] = value -- the client's word
		end
		return place
	end,

	-- For dock. Of the client's own windows the one that it opens later is the lower one: Patella.ini has their order.
	index = function(part: Part, column: string): number?
		if gone[part.key] then
			gone[part.key] = nil
			return nil
		end
		local open = keysIn(column)
		local index = indexIn(kept.columns[column] or {}, open, part.key)
		if index and isLogin and clients[part.key] then
			for place = index, #open do
				if clients[open[place]] then
					index = place + 1
				end
			end
		end
		return index
	end,

	-- While windows open one after the other their indexes change. So the list is what counts, not the index.
	note = function(part: Part, place: Place)
		if isOver then
			return
		end
		kept.windows[part.key] = place
		takeOut(kept, part.key, place.column)
		if place.column then
			kept.columns[place.column] = merged(kept.columns[place.column] or {}, keysIn(place.column))
		end
		save()
	end,

	-- It was closed, and opens again as the lowest. The client closes the mods' windows at a logout, too, before all others.
	forget = function(part: Part, isByClient: boolean)
		keys[part.name] = nil
		if isOver then
			return
		end
		if isByClient and isOfMod(part.key) then
			gone[part.key] = true
			noteClosed(part.key, true)
			save()
			return
		end
		takeOut(kept, part.key)
		local place = kept.windows[part.key]
		kept.windows[part.key] = if place and staysForNextGame(part.key) then whereOnly(part.key, place) else nil
		if mayBeMany(part.key) then
			noteClosed(part.key, true)
		end
		save()
	end,

	-- ---- The panel ----

	-- Whether the row with this name has a place that the player knows. The client's four always have one.
	hasPanelPlace = function(name: string): boolean
		return fixed[name] or table.find(kept.panel, name) ~= nil
	end,

	-- Where the row with this name belongs among those that are there. A new one comes below the others, but one of the client's
	-- above those that other modules have added.
	panelIndex = function(name: string, open: { string }): number
		local rank = table.find(kept.panel, name)
		if rank == nil and not fixed[name] then
			return #open + 1
		end
		local index = #open + 1
		for place, other in open do
			if (table.find(kept.panel, other) or if fixed[other] then 0 else math.huge) > (rank or 0) then
				index = place
				break
			end
		end
		-- At a login the client opens its four in the order that they had.
		if fixed[name] and (rank == nil or (isLogin and not opened[name])) then
			for place = index, #open do
				if fixed[open[place]] then
					index = place + 1
				end
			end
		end
		opened[name] = true
		return index
	end,

	notePanel = function(order: { string })
		if not isOver then
			kept.panel = merged(kept.panel, order)
			save()
		end
	end,
}
