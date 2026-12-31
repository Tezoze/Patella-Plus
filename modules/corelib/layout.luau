--!strict
-- Where the windows are: in a column, or floating over the screen. All of them stay in one layer. A column is only a rectangle
-- and a list, and what moves a window is its left, top, width and height.

local arrange = require("column")
local put = require("put")

local TITLE = 15 -- the height of the frame's upper edge, with the title
local FRAME = TITLE + 4 -- and with the lower edge; a minimized window is as high
local MIN_WIDTH, MAX_WIDTH = 120, 600 -- of a window that floats
local PATTERN = 96 -- the height of the background's picture

-- With the frame. most: math.huge where there is no limit.
export type Sizes = { height: number, least: number, most: number }

export type Column = {
	name: string,
	element: Element, -- the module's: its box is the column
	x: number, y: number, width: number, height: number,
	isMeasured: boolean, -- those are known; until then its windows wait
	windows: { Window }, -- from the top
	free: Element, -- what is below the last one
	freeStart: number, -- of the background's pattern in it
	gap: Element, -- the black place of one that the mouse holds
}

export type Window = {
	id: string?,
	root: Element,
	height: number, least: number, most: number, -- with the frame; column.luau reads them
	restored: Sizes?, -- those that it gets back: it is minimized
	x: number, y: number, width: number,
	floatWidth: number, -- its width while it floats
	canFloat: boolean, -- the mouse can pull it out of its column
	column: Column?, -- nil: it floats, unless it isn't placed yet
	isPlaced: boolean,
	isClosed: boolean,
	styles: { [string]: string }, -- as they were set last
	told: Place?,
	placeHandlers: { (place: Place) -> () },
	closeHandlers: { () -> () },
}

local layer = ui.create("div")
layer:setClass("corelib-windows", true)
layer:setStyle("pointer-events", "none") -- only the windows in it take the mouse
local screenWidth, screenHeight = 0, 0 -- 0: not known yet

local columns: { Column } = {}
local windows: { Window } = {} -- all that are open
local held: Window? = nil -- the mouse moves it, or changes its size
local isDragged = false -- it moves it
local lastRoom: number? = nil

local function freeHeight(column: Column): number
	local free = column.height
	for _, window in column.windows do
		free -= window.height
	end
	return free
end

-- ---- What is on the screen ----

local function setStyle(window: Window, name: string, value: string)
	if window.styles[name] ~= value then
		window.styles[name] = value
		window.root:setStyle(name, value)
	end
end

local function show(window: Window)
	setStyle(window, "left", `{window.x}px`)
	setStyle(window, "top", `{window.y}px`)
	setStyle(window, "width", `{window.width}px`)
	setStyle(window, "height", `{window.height}px`)
	-- In a column the background's pattern goes on from window to window.
	local column = window.column
	local start = if column then (window.y - column.y) % PATTERN else 0
	setStyle(window, "decorator", `skin(frame), skin(background -{start}px)`)
end

local function showColumn(column: Column)
	if not column.isMeasured then
		return
	end
	local y = column.y
	local gapY, gapHeight = 0, 0
	for _, window in column.windows do
		window.x, window.width = column.x, column.width
		if window == held and isDragged then
			gapY, gapHeight = y, window.height
			window.y = math.clamp(window.y, column.y, column.y + math.max(column.height - window.height, 0))
		else
			window.y = y
		end
		show(window)
		y += window.height
	end
	put(column.gap, column.x, gapY, column.width, gapHeight)
	put(column.free, column.x, y, column.width, column.y + column.height - y)
	local start = (y - column.y) % PATTERN
	if start ~= column.freeStart then
		column.freeStart = start
		column.free:setStyle("decorator", `skin(border) border-box, skin(background -{start}px) padding-box`)
	end
end

-- No part of it is ever outside of the screen.
local function showFloating(window: Window)
	if screenWidth > 0 then
		window.floatWidth = math.clamp(window.floatWidth, MIN_WIDTH, math.clamp(screenWidth, MIN_WIDTH, MAX_WIDTH))
		window.height = math.max(math.min(window.height, window.most, screenHeight), FRAME)
		window.x = math.clamp(window.x, 0, math.max(screenWidth - window.floatWidth, 0))
		window.y = math.clamp(window.y, 0, math.max(screenHeight - window.height, 0))
	end
	window.width = window.floatWidth
	show(window)
end

-- ---- What the modules hear ----

local function placeOf(window: Window): Place
	local isMinimized = window.restored ~= nil
	local height = (if window.restored then window.restored.height else window.height) - FRAME
	if window.column then
		local index = table.find(window.column.windows, window)
		return { height = height, isMinimized = isMinimized, isFloating = false, column = window.column.name, index = index }
	end
	return { height = height, isMinimized = isMinimized, isFloating = true, width = window.width, x = window.x, y = window.y }
end

local function isSame(one: Place, other: Place): boolean
	return one.height == other.height
		and one.isMinimized == other.isMinimized
		and one.isFloating == other.isFloating
		and one.column == other.column
		and one.index == other.index
		and one.width == other.width
		and one.x == other.x
		and one.y == other.y
end

-- What the modules are still to hear, the oldest first: which handler of the window is called with what.
type News = { window: Window, handler: (any) -> (), place: Place? }
local news: { News } = {}
local rest: Connection? = nil -- the timer for what one call couldn't deliver

-- The functions are other modules', so modules.call runs them: a mistake in one is that module's.
local function deliver()
	local isFirst = news[1] ~= nil and rest == nil
	if isFirst then
		-- One that takes too long ends this call, too. Then the others hear of it here.
		-- There may be too many timers already: then nobody does.
		local isSet, its = pcall(timers.after, 50, function()
			rest = nil
			deliver()
		end)
		rest = if isSet then its else nil
	end
	while news[1] do
		local its = table.remove(news, 1) :: News
		if its.place == nil or not its.window.isClosed then
			modules.call(its.handler, its.place)
		end
	end
	if isFirst and rest then
		rest:stop()
		rest = nil
	end
	local room = -1
	for _, column in columns do
		room = math.max(room, if column.isMeasured then math.max(freeHeight(column), 0) else -1)
	end
	if room >= 0 and room ~= lastRoom then
		lastRoom = room
		client.setRoom(room) -- mods ask for it before they open a window
	end
end

-- After each change, when everything is in its place: what the modules do then is a change of its own. closed: the windows that
-- it has ended.
local function tell(closed: { Window })
	for _, window in closed do
		for _, handler in window.closeHandlers do
			table.insert(news, { window = window, handler = handler })
		end
	end
	for _, window in if held then {} else windows do -- held: it isn't in its place yet
		local place = placeOf(window)
		if window.isPlaced and (window.told == nil or not isSame(window.told, place)) then
			window.told = place
			for _, handler in window.placeHandlers do
				table.insert(news, { window = window, handler = handler, place = place })
			end
		end
	end
	deliver()
end

-- ---- Changes: each gives the windows that it has closed, for tell ----

local function takeOut(window: Window)
	local column = window.column
	if column then
		table.remove(column.windows, table.find(column.windows, window) :: number)
		window.column = nil
		showColumn(column)
	end
end

local function remove(window: Window)
	window.isClosed = true
	if held == window then
		held, isDragged = nil, false
	end
	takeOut(window)
	table.remove(windows, table.find(windows, window) :: number)
	window.root:remove()
end

-- The windows of a column share its height anew; those that have no room any more are closed.
local function share(column: Column, change: arrange.Change?): { Window }
	if not column.isMeasured then
		return {}
	end
	local result = arrange(column.height, column.windows :: { any }, change)
	column.windows = result.windows :: { any }
	for index, window in column.windows do
		window.height = result.heights[index]
	end
	local closed = result.closed :: { any }
	for index, window: Window in closed do
		window.column = nil -- column.windows is without it already
		window.height = result.lastHeights[index]
		remove(window)
	end
	showColumn(column)
	return closed
end

-- What it leaves gets its room back.
local function leave(window: Window)
	takeOut(window)
	if not window.isPlaced then
		window.isPlaced = true
		window.root:setStyle("display", nil)
	end
end

-- index: from 1 at the top; nil: below the others.
local function dock(window: Window, column: Column, index: number?): { Window }
	leave(window)
	if #column.windows == 0 then
		local box = column.element:box() -- it may have been hidden, and shown again since the last "resize"
		column.isMeasured = box ~= nil and box.width * box.height > 0
		if box then
			column.x, column.y, column.width, column.height = box.x, box.y, box.width, box.height
		end
	end
	window.root:setClass("floating", false)
	window.root:setStyle("z-index", nil) -- not in front any more
	window.column = column
	if not column.isMeasured then
		table.insert(column.windows, math.min(index or math.huge, #column.windows + 1), window)
	end
	return share(column, { kind = "new", window = window, index = index })
end

local function float(window: Window, x: number, y: number)
	leave(window)
	window.root:setClass("floating", true)
	window.root:toFront()
	window.x, window.y = x, y
	showFloating(window)
end

local function setHeight(window: Window, height: number): { Window }
	local column = window.column
	if column and column.isMeasured then
		return share(column, { kind = "size", window = window, height = height })
	end
	window.height = math.max(math.min(height, window.most), window.least)
	if window.isPlaced and column == nil then
		showFloating(window)
	end
	return {}
end

local function setLimits(window: Window, least: number, most: number)
	window.least, window.most = least, most
	window.root:setClass("fixed", least == most)
end

local function setSizes(window: Window, sizes: Sizes): { Window }
	setLimits(window, sizes.least, sizes.most)
	return setHeight(window, sizes.height)
end

local function setMinimized(window: Window, isMinimized: boolean): { Window }
	local restored = window.restored
	if isMinimized == (restored ~= nil) then
		return {}
	end
	window.root:setClass("minimized", isMinimized)
	if restored then
		window.restored = nil
		return setSizes(window, restored)
	end
	-- What it gives up stays free, so that nothing else has moved when it is restored.
	window.restored = { height = window.height, least = window.least, most = window.most }
	window.height, window.least, window.most = FRAME, FRAME, FRAME
	if window.column then
		return share(window.column, { kind = "size", window = window, height = FRAME })
	elseif window.isPlaced then
		showFloating(window)
	end
	return {}
end

-- ---- The mouse holds a window ----

local function hold(window: Window, isMoved: boolean)
	held, isDragged = window, isMoved
end

local function letGo(window: Window)
	held, isDragged = nil, false
	if window.column then
		window.root:setStyle("z-index", nil)
		showColumn(window.column)
	end
end

-- In its column it changes places with those whose middle it passes.
local function dragTo(window: Window, x: number, y: number)
	local column = window.column
	if column then
		window.y = math.clamp(y, column.y, column.y + math.max(column.height - window.height, 0))
		share(column, { kind = "drag", window = window, top = window.y - column.y })
	else
		window.x, window.y = x, y
		showFloating(window)
	end
end

-- ---- Columns ----

local function findColumn(name: string): Column?
	for _, column in columns do
		if column.name == name then
			return column
		end
	end
	return nil
end

local function columnAt(x: number, y: number): Column?
	for _, column in columns do
		if x >= column.x and x < column.x + column.width and y >= column.y and y < column.y + column.height then
			return column
		end
	end
	return nil
end

-- The first that has room for it, or else the first of all.
local function columnFor(window: Window): Column?
	for _, column in columns do
		if not column.isMeasured or freeHeight(column) >= window.least then
			return column
		end
	end
	return columns[1]
end

local function measure(column: Column)
	local box = column.element:box()
	if box == nil or (not column.isMeasured and box.width * box.height == 0) then
		return -- it isn't laid out yet
	end
	if column.isMeasured and box.x == column.x and box.y == column.y and box.width == column.width and box.height == column.height then
		return -- "resize" and "move" come both
	end
	column.x, column.y, column.width, column.height = box.x, box.y, box.width, box.height
	local closed = {}
	if column.isMeasured then
		closed = share(column)
	else
		local waiting = column.windows
		column.windows, column.isMeasured = {}, true
		showColumn(column)
		for _, window in waiting do
			for _, other in share(column, { kind = "new", window = window }) do
				table.insert(closed, other)
			end
		end
	end
	tell(closed)
end

local function addColumn(name: string, element: Element)
	local column: Column = {
		name = name, element = element,
		x = 0, y = 0, width = 0, height = 0, isMeasured = false,
		windows = {},
		free = ui.create("div", layer), freeStart = -1, gap = ui.create("div", layer),
	}
	column.free:setClass("corelib-free", true)
	column.gap:setClass("corelib-gap", true)
	table.insert(columns, column)
	for _, kind in { "resize", "move" } do
		element:on(kind, function()
			measure(column)
		end)
	end
	measure(column)
end

-- Its windows must have gone elsewhere before.
local function removeColumn(column: Column)
	table.remove(columns, table.find(columns, column) :: number)
	column.free:remove()
	column.gap:remove()
end

layer:on("resize", function()
	local box = layer:box()
	if box == nil or box.width == 0 or box.height == 0 then
		return
	end
	screenWidth, screenHeight = box.width, box.height
	for _, window in windows do
		if window.isPlaced and window.column == nil then
			showFloating(window)
		end
	end
	tell({})
end)

return {
	FRAME = FRAME,
	layer = layer,
	windows = windows,
	screenSize = function(): (number, number)
		return screenWidth, screenHeight
	end,
	freeHeight = freeHeight,
	findColumn = findColumn, columnAt = columnAt, columnFor = columnFor, addColumn = addColumn, removeColumn = removeColumn,
	dock = dock, float = float, remove = remove,
	setHeight = setHeight, setLimits = setLimits, setSizes = setSizes, setMinimized = setMinimized,
	hold = hold, letGo = letGo, dragTo = dragTo,
	tell = tell,
}
