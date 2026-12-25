-- The screen of the game: the map and the console at the left, a column of windows at the right.
-- Where the map, the console and the four at the top are is still a makeshift.
local corelib = modules.require("corelib")

local COLUMN = 176 -- its width
local SPLITTER = 5
local BORDER = 2 -- around the four at the top

local screen = ui.load("screen.rml"):find("screen")
local map, console, top = screen:find("map"), screen:find("console"), screen:find("top")
local splitter, column = screen:find("splitter"), screen:find("column")

local parts = {} -- by name: the map, the console and those at the top, as the client told them last
local tops = {} -- those at the top, in order
local windows = {} -- by the name of the part in it
local width, height = 0, 0
local consoleHeight = nil -- that the player wants; nil: the client's
local mapHeight = 0

local function put(element, x, y, w, h)
	element:setStyle("left", `{x}px`)
	element:setStyle("top", `{y}px`)
	element:setStyle("width", `{w}px`)
	element:setStyle("height", `{h}px`)
end

local function mostOfMap()
	return math.max(math.min(height - parts.console.minHeight - SPLITTER, parts.map.maxHeight), parts.map.minHeight)
end

local function layOut()
	if width == 0 or parts.map == nil or parts.console == nil then
		return
	end
	local left = width - COLUMN
	mapHeight = height - SPLITTER - (consoleHeight or parts.console.height)
	mapHeight = math.max(math.min(mapHeight, mostOfMap()), parts.map.minHeight)
	put(map, 0, 0, left, mapHeight)
	put(splitter, 0, mapHeight, left, SPLITTER)
	put(console, 0, mapHeight + SPLITTER, left, height - mapHeight - SPLITTER)

	local y = BORDER
	for _, its in tops do
		put(its.element, BORDER, y, COLUMN - 2 * BORDER, parts[its.name].height)
		y += parts[its.name].height
	end
	y += BORDER
	put(top, left, 0, COLUMN, y)
	put(column, left, y, COLUMN, math.max(height - y, 0))
end

local function addPart(name, parent)
	local element = ui.create("part", parent)
	element:setAttribute("name", name)
	return element
end

-- ---- The windows ----

local function open(part)
	local window = corelib.window({
		id = part.name,
		title = part.title,
		titleTooltip = part.titleTooltip,
		icon = part.icon,
		height = part.height,
		minHeight = part.minHeight,
		maxHeight = part.maxHeight,
		width = part.place and part.place.width,
		canFloat = part.canFloat,
		hasUp = part.hasUp,
	})
	window.root:setClass("of-mod", string.sub(part.name, 1, 4) == "mod-")
	addPart(part.name, window.content)
	windows[part.name] = { window = window, part = part }

	window:onUp(function()
		client.press(part.name, "up")
	end)
	window:onPlace(function(place)
		client.remember(part.name, place)
	end)
	window:onClose(function()
		if windows[part.name] ~= nil then -- else the client has closed it
			windows[part.name] = nil
			client.close(part.name)
		end
	end)

	local place = part.place or {}
	if place.isMinimized then
		window:minimize()
	end
	if place.isFloating then
		window:float(place.x or 0, place.y or 0)
	else
		window:dock()
	end
end

local function change(its, part)
	local window, before = its.window, its.part
	its.part = part
	window:setTitle(part.title, part.titleTooltip)
	window:setUp(part.hasUp)
	if part.icon ~= before.icon then
		window:setIcon(part.icon)
	end
	if part.minHeight ~= before.minHeight or part.maxHeight ~= before.maxHeight then
		window:setLimits(part.minHeight, part.maxHeight)
	end
	if part.height ~= before.height then
		window:setHeight(part.height)
	end
end

-- ---- What the client tells ----

client.onOpen(function(part)
	if part.name == "map" or part.name == "console" then
		parts[part.name] = part
	elseif part.maxHeight == part.height and not part.canFloat then
		parts[part.name] = part
		table.insert(tops, { name = part.name, element = addPart(part.name, top) })
	else
		open(part)
	end
	layOut()
end)

client.onChange(function(part)
	if windows[part.name] ~= nil then
		change(windows[part.name], part)
	elseif parts[part.name] ~= nil then
		parts[part.name] = part
		layOut()
	end
end)

client.onClose(function(name)
	local its = windows[name]
	if its ~= nil then
		windows[name] = nil
		its.window:close()
		return
	end
	parts[name] = nil
	if name == "console" then
		consoleHeight = nil
	end
	for index, one in tops do
		if one.name == name then
			one.element:remove()
			table.remove(tops, index)
			break
		end
	end
	layOut()
end)

-- ---- The screen ----

corelib.column("right", column)

corelib.splitter(splitter, {
	get = function()
		return mapHeight
	end,
	set = function(wanted)
		consoleHeight = height - SPLITTER - wanted
		client.remember("console", { height = consoleHeight })
		layOut()
	end,
	least = function()
		return parts.map.minHeight
	end,
	most = mostOfMap,
})

local function measure()
	local box = screen:box()
	if box ~= nil then
		width, height = box.width, box.height
		layOut()
	end
end
screen:on("resize", measure)
measure()

return {}
