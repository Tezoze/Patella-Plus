-- A makeshift screen until corelib has windows: everything where the client had it, in plain frames that can only be closed.
local COLUMN = 176 -- its width
local SPLITTER = 5
local BORDER = 2 -- around the four windows at the top
local LEFT, TITLE, BELOW = 4, 15, 4 -- of a frame, around the client's part
local FRAME = TITLE + BELOW

local screen = ui.load("screen.rml"):find("screen")
local map, console, top = screen:find("map"), screen:find("console"), screen:find("top")

local parts = {} -- by name: the map, the console and those at the top
local tops = {} -- their elements, in order
local windows = {} -- in the column, from its top
local floats = {}
local area = 0 -- the column's height
local width, height = 0, 0
local consoleHeight -- as it was before the main window's size changed
local consoleNow
local hasLeft = false

local function put(element, x, y, w, h)
	element:setStyle("left", `{x}px`)
	element:setStyle("top", `{y}px`)
	element:setStyle("width", `{w}px`)
	element:setStyle("height", `{h}px`)
end

local function least(window)
	return window.part.minHeight + FRAME
end

local function room()
	local free = area
	for _, window in windows do
		free -= window.height
	end
	return free
end

local function drop(list, name)
	for index, window in list do
		if window.part.name == name then
			window.element:remove()
			return table.remove(list, index)
		end
	end
	return nil
end

local function shut(window)
	drop(windows, window.part.name)
	client.close(window.part.name)
end

-- What doesn't fit any more, from the top, gets lower or is closed.
local function fit()
	local free = area
	for _, window in table.clone(windows) do
		if free < least(window) and free < window.height then
			shut(window)
		else
			window.height = math.min(window.height, free)
			free -= window.height
		end
	end
end

-- Room for one more, from the bottom up: only as much as it needs at least.
local function makeRoom(new)
	local free = room()
	if free >= new.height then
		return
	end
	local needed = math.max(least(new), free)
	for index = #windows, 1, -1 do
		if free >= needed then
			break
		end
		local window = windows[index]
		local height = math.max(window.height - needed + free, least(window))
		free += window.height - height
		window.height = height
		if free < needed then
			shut(window)
			free += height
		end
	end
	new.height = math.max(math.min(new.height, free), least(new))
end

-- One has grown: the lowest that can give up something does.
local function shrink()
	for index = #windows, 1, -1 do
		local missing = -room()
		if missing <= 0 then
			return
		end
		windows[index].height = math.max(windows[index].height - missing, math.min(windows[index].height, least(windows[index])))
	end
end

local function show(window, x, y, w)
	put(window.element, x, y, w, window.height)
	put(window.body, LEFT, TITLE, w - 2 * LEFT, window.height - FRAME)
end

local function layOut()
	if width == 0 or parts.map == nil or parts.console == nil then
		return
	end
	local left = width - COLUMN
	local lowest = math.max(parts.console.minHeight, consoleHeight or parts.console.height)
	local mapHeight = math.max(height - lowest - SPLITTER, parts.map.minHeight)
	mapHeight = math.min(mapHeight, math.max(height - parts.console.minHeight - SPLITTER, parts.map.minHeight), parts.map.maxHeight)
	consoleNow = height - SPLITTER - mapHeight
	put(map, 0, 0, left, mapHeight)
	put(console, 0, mapHeight + SPLITTER, left, consoleNow)

	local y = BORDER
	for _, its in tops do
		local part = parts[its.name]
		put(its.element, BORDER, y, COLUMN - 2 * BORDER, part.height)
		y += part.height
	end
	y += BORDER
	put(top, left, 0, COLUMN, y)
	if height - y ~= area then
		area = height - y
		fit()
	end
	for _, window in windows do
		show(window, left, y, COLUMN)
		y += window.height
	end
	for _, window in floats do
		local place = window.part.place
		local w = place.width or COLUMN
		show(window, math.clamp(place.x or 0, 0, math.max(0, width - w)), math.clamp(place.y or 0, 0, math.max(0, height - window.height)), w)
	end
	client.setRoom(math.max(0, room()))
end

local function part(name, parent)
	local element = ui.create("part", parent)
	element:setAttribute("name", name)
	return element
end

local function name(window)
	window.element:find("title").text = window.part.title
	window.element:find("title"):setAttribute("tooltip", window.part.titleTooltip)
	window.element:find("up"):setStyle("display", if window.part.hasUp then "block" else "none")
end

local function open(its)
	local window = { part = its, height = its.height + FRAME, element = ui.load("window.rml", { parent = screen }) }
	window.body = part(its.name, window.element)
	window.element:find("close"):on("click", function()
		client.close(its.name)
	end)
	window.element:find("up"):on("click", function()
		client.press(its.name, "up")
	end)
	name(window)
	if its.place ~= nil and its.place.isFloating then
		table.insert(floats, window)
	else
		makeRoom(window)
		table.insert(windows, window)
	end
end

client.onOpen(function(its)
	if its.name == "map" or its.name == "console" then
		parts[its.name] = its
	elseif its.maxHeight == its.height and not its.canFloat then
		parts[its.name] = its
		table.insert(tops, { name = its.name, element = part(its.name, top) })
	else
		open(its)
	end
	layOut()
end)

client.onChange(function(its)
	if parts[its.name] ~= nil then
		parts[its.name] = its
	end
	for _, list in { windows, floats } do
		for _, window in list do
			if window.part.name == its.name then
				local wanted = its.height + FRAME
				local grows = wanted > window.part.height + FRAME and wanted > window.height
				if its.height ~= window.part.height then
					window.height = wanted
				end
				window.part = its
				window.height = math.max(window.height, least(window))
				name(window)
				if grows and list == windows then
					shrink()
					fit()
				end
			end
		end
	end
	layOut()
end)

-- After an error of the server the client's windows stay behind its message, so the layout does, too, until the next game.
game.onLeave(function()
	hasLeft = true
end)
game.onEnter(function()
	hasLeft = false
	for _, list in { tops, windows, floats } do
		for _, its in list do
			its.element:remove()
		end
		table.clear(list)
	end
	table.clear(parts)
	consoleHeight, consoleNow = nil, nil
end)

client.onClose(function(closed)
	if hasLeft then
		return
	end
	parts[closed] = nil
	for index, its in tops do
		if its.name == closed then
			its.element:remove()
			table.remove(tops, index)
			break
		end
	end
	if drop(windows, closed) == nil then
		drop(floats, closed)
	end
	layOut()
end)

local function measure()
	local box = screen:box()
	if box ~= nil then
		width, height = box.width, box.height
		consoleHeight = consoleNow
		layOut()
	end
end
screen:on("resize", measure)
measure()

return {}
