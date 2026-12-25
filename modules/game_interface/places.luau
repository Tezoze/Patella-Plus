--!strict
-- What is kept of the windows' places, for all characters: in which column a window is and between which others, where it floats,
-- and the order of the panel. A save, which starts all modules anew, finds everything as it was. At a login the bags are new
-- ones, and the heights are those that the client keeps; it keeps all of a mod's window, too, but not its column.

local corelib = modules.require("corelib")

local NAME = "places" -- in storage
local MOST = 100 -- names of windows that aren't open, in one column

type Kept = {
	panel: { string },
	columns: { [string]: { string } }, -- the keys of the windows, from the top; with those that aren't open yet
	windows: { [string]: Place },
}

-- The client opens these again by itself at a login, in the order in which they were.
local clients = { skills = true, battle = true, vip = true }

local function staysForNextGame(key: string): boolean
	return clients[key] == true or string.sub(key, 1, 4) == "mod-"
end

-- ---- What was kept: the file may have been changed by hand ----

local function namesOf(value: any): { string }
	local names: { string } = {}
	local all: { [any]: any } = if type(value) == "table" then value else {}
	for _, name in all do
		if type(name) == "string" and not table.find(names, name) then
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

local function read(): Kept
	local its = storage.getShared(NAME)
	its = if type(its) == "table" then its else {}
	local kept: Kept = { panel = namesOf(its.panel), columns = {}, windows = {} }
	local columns: { [any]: any } = if type(its.columns) == "table" then its.columns else {}
	for name, list in columns do
		kept.columns[tostring(name)] = namesOf(list)
	end
	local windows: { [any]: any } = if type(its.windows) == "table" then its.windows else {}
	for key, place in windows do
		kept.windows[tostring(key)] = placeOf(place)
	end
	return kept
end

local kept = read()
local isLogin = false -- the game's window has come with a login, not with a save
local isOver = true -- it is gone
local keys: { [string]: string } = {} -- of the open windows, by name
local gone: { [string]: boolean } = {} -- mods' windows that the client has closed; the next login finds them where they were

local function save()
	storage.setShared(NAME, kept)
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

local function takeOut(key: string, but: string?)
	for name, list in kept.columns do
		local index = table.find(list, key)
		if index and name ~= but then
			table.remove(list, index)
		end
	end
end

-- Of a window that is closed: where it opens again.
local function whereOnly(place: Place): Place
	if place.isFloating then
		return { isFloating = true, x = place.x, y = place.y, width = place.width } :: any
	end
	return { column = place.column } :: any
end

return {
	-- The game's window is open, before any of its parts. isSaved: it was open already when the player saved a module.
	begin = function(isSaved: boolean)
		isLogin, isOver = not isSaved, false
		table.clear(gone)
		if isSaved then
			return
		end
		for _, list in kept.columns do
			for index = #list, 1, -1 do
				if not staysForNextGame(list[index]) then
					table.remove(list, index)
				end
			end
		end
		for key, place in kept.windows do
			kept.windows[key] = if staysForNextGame(key) then whereOnly(place) else nil
		end
		kept.panel = {} -- the client opens the four in the order that they had
		save()
	end,

	-- It is gone, and all that was in it goes, too. That changes no places.
	finish = function()
		isOver = true
	end,

	-- ---- The windows ----

	of = function(part: Part): Place
		keys[part.name] = part.key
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
		takeOut(part.key, place.column)
		if place.column then
			kept.columns[place.column] = merged(kept.columns[place.column] or {}, keysIn(place.column))
		end
		save()
	end,

	-- It was closed, and opens again as the lowest. The client closes the mods' windows at a logout, too, before all others.
	forget = function(part: Part, isByClient: boolean)
		if isOver then
			return
		end
		if isByClient and string.sub(part.key, 1, 4) == "mod-" then
			gone[part.key] = true
			return
		end
		takeOut(part.key)
		local place = kept.windows[part.key]
		kept.windows[part.key] = if place and staysForNextGame(part.key) then whereOnly(place) else nil
		save()
	end,

	-- ---- The panel ----

	panelIndex = function(name: string, open: { string }): number?
		return indexIn(kept.panel, open, name)
	end,

	notePanel = function(order: { string })
		kept.panel = order
		save()
	end,
}
