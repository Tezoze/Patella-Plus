--!strict
-- The screen of the game: the map and the console in the middle, at the right the panel and below it a column of windows.
-- Other modules can add columns at both sides, and put something of their own over the map.

local corelib = modules.require("corelib")
local panel = require("panel")
local places = require("places")

local WIDTH = 176 -- of a column
local SPLITTER = 5
local MAP_FRAME = 5 -- around what is seen of the world, which is 15 tiles wide and 11 high
local PANEL_FRAME = 2

local function idIn(root: Element, id: string): Element
	return root:find(id) :: Element
end

local page = ui.load("screen.rml")
local screen, layer = idIn(page, "screen"), idIn(page, "layer")
local left, middle, right = idIn(screen, "left"), idIn(screen, "middle"), idIn(screen, "right")
local mapElement, splitter, consoleElement = idIn(middle, "map"), idIn(middle, "splitter"), idIn(middle, "console")
local gap, background = idIn(middle, "gap"), idIn(middle, "background")
local panelElement, rows = idIn(right, "panel"), idIn(right, "rows")

export type Rectangle = { x: number, y: number, width: number, height: number }
export type Boxes = { map: Rectangle, console: Rectangle, panel: Rectangle }

local width, height = 0, 0 -- of the screen; 0: not known yet
type Console = { minHeight: number, height: number, place: Place? }
local map: Part? = nil -- while there is a game
local console: Console? = nil -- while a module makes it; else the map has its room
local isStarting = true -- what is open already is told before any timer runs
local isSaved = false -- this set of modules came while the game was open: the player has saved a file
local mapHeight = 0
local slack = 0 -- what the map had besides: its picture is made for both
local panelHeight = 0 -- of its rows
local isLaidOut = false -- this game has had a layout
local keptHeight: number? = nil -- of the console: the client has it

type Side = { name: string, element: Element }
local leftSide: { Side } = {} -- from the edge of the screen to the middle, both
local rightSide: { Side } = { { name = "right", element = idIn(right, "windows") } } -- the first is below the panel

local layoutHandlers: { (boxes: Boxes) -> () } = {}
local told: Boxes? = nil -- as they heard it last, in this game

-- ---- The layout ----

local function mostOfMap(itsMap: Part, itsConsole: Console): number
	return math.max(height - itsConsole.minHeight - SPLITTER, itsMap.minHeight)
end

-- The map is only as high as what is seen of the world, whose sides are always 15 to 11.
local function heightIn(itsMap: Part, room: number, itsWidth: number): number
	local seen = math.clamp((room - 2 * MAP_FRAME) * 15 // 11 + 2, 0, math.max(itsWidth - 2 * MAP_FRAME, 0))
	return math.min(seen * 11 // 15 + 2 * MAP_FRAME, itsMap.maxHeight)
end

-- The console is as high as it was when the last game ended, if that leaves enough for the map.
local function firstHeights(itsMap: Part, itsConsole: Console, itsWidth: number)
	keptHeight = if itsConsole.place then itsConsole.place.height else nil
	local wanted = math.max(keptHeight or itsConsole.height, itsConsole.minHeight)
	if height - wanted - SPLITTER < itsMap.minHeight then
		wanted = itsConsole.minHeight
	end
	mapHeight = math.max(height - wanted - SPLITTER, itsMap.minHeight)
	local kept = if isSaved then storage.getShared("slack") else nil
	slack = if type(kept) == "number" and kept % 1 == 0 then math.clamp(kept, -1, math.max(height - mapHeight, 0)) else 0
	-- "Don't stretch" may have been switched off since: the client would now make a higher picture for it.
	if isSaved and heightIn(itsMap, mapHeight + slack, itsWidth) > mapHeight then
		slack = if heightIn(itsMap, mapHeight - 1, itsWidth) == mapHeight then -1 else 0
	end
end

-- The map gets what the console leaves, and the console what the map doesn't take of that.
local function newHeights(itsMap: Part, itsConsole: Console, itsConsoleHeight: number, itsWidth: number)
	local room = math.clamp(height - itsConsoleHeight - SPLITTER, itsMap.minHeight, mostOfMap(itsMap, itsConsole))
	mapHeight = heightIn(itsMap, room, itsWidth)
	if slack ~= room - mapHeight then
		slack = room - mapHeight
		pcall(storage.setShared, "slack", slack) -- there may be no room for it
	end
end

local function isSame(one: Rectangle, other: Rectangle): boolean
	return one.x == other.x and one.y == other.y and one.width == other.width and one.height == other.height
end

local function tellLayout(boxes: Boxes)
	if told and isSame(told.map, boxes.map) and isSame(told.console, boxes.console) and isSame(told.panel, boxes.panel) then
		return
	end
	for _, box in boxes :: any do
		table.freeze(box) -- the handlers get the same ones
	end
	table.freeze(boxes :: any)
	told = boxes
	for _, handler in layoutHandlers do
		modules.call(handler, boxes)
		if told ~= boxes then
			return -- it has changed the layout, and all have heard of the new one
		end
	end
end

-- isAnew: the heights of the map and the console, too. Each time they may come out one pixel different, so else they stay.
local function layOut(isAnew: boolean)
	local itsMap, itsConsole = map, console
	if width == 0 then
		return
	elseif itsMap == nil then
		-- Without a box the columns wait for the next game's panel, and their windows with them.
		told = nil
		corelib.put(left, 0, 0, 0, 0)
		corelib.put(right, 0, 0, 0, 0)
		return
	end
	-- With more columns than the screen has room for the last ones lie over each other, and the middle has no width.
	local leftWidth, rightWidth = math.min(#leftSide * WIDTH, width), math.min(#rightSide * WIDTH, width)
	local middleWidth = math.max(width - leftWidth - rightWidth, 0)
	if itsConsole == nil then
		mapHeight = heightIn(itsMap, math.max(height, itsMap.minHeight), middleWidth)
		slack = math.max(height - mapHeight, 0)
	elseif not isLaidOut then
		isLaidOut = true
		firstHeights(itsMap, itsConsole, middleWidth)
		isAnew = not isSaved
	end
	if isAnew and itsConsole then
		newHeights(itsMap, itsConsole, height - SPLITTER - mapHeight, middleWidth)
	end
	local below = if itsConsole then mapHeight + SPLITTER else height
	local now = math.max(height - below, 0)
	if itsConsole then
		local kept = math.max(now, itsConsole.minHeight - 1) -- one less by the rounding of the map's height
		if kept ~= keptHeight then
			keptHeight = kept
			client.remember("console", { height = kept })
		end
	end
	corelib.put(middle, leftWidth, 0, middleWidth, height)
	corelib.put(mapElement, 0, 0, middleWidth, mapHeight + slack) -- the splitter is over it
	corelib.put(gap, 0, mapHeight + slack, middleWidth, math.max(-slack, 0))
	corelib.put(background, 0, -mapHeight - slack, middleWidth, mapHeight) -- its tiles begin at the top of the screen
	corelib.put(splitter, 0, mapHeight, middleWidth, if itsConsole then SPLITTER else 0)
	corelib.put(consoleElement, 0, below, middleWidth, now)

	corelib.put(left, 0, 0, leftWidth, height)
	for index, side in leftSide do
		corelib.put(side.element, math.clamp(leftWidth - WIDTH, 0, (index - 1) * WIDTH), 0, WIDTH, height)
	end
	corelib.put(right, width - rightWidth, 0, rightWidth, height)
	panelHeight = panel.height()
	local framed = panelHeight + 2 * PANEL_FRAME
	corelib.put(panelElement, rightWidth - WIDTH, 0, WIDTH, framed)
	for index, side in rightSide do
		local top = if index == 1 then framed else 0
		corelib.put(side.element, math.max(rightWidth - index * WIDTH, 0), top, WIDTH, height - top)
	end
	tellLayout({
		map = { x = leftWidth, y = 0, width = middleWidth, height = mapHeight },
		console = { x = leftWidth, y = below, width = middleWidth, height = now },
		panel = { x = width - WIDTH, y = 0, width = WIDTH, height = framed },
	})
end

-- ---- The console ----

local function showConsole(its: Console)
	console = its
	isLaidOut = false
	layOut(false)
end

local function hideConsole()
	console, isLaidOut = nil, false
	layOut(false)
end

-- ---- The windows ----

-- window: corelib's. isOwn: a module has made it itself, with showWindow. isKept: the client keeps its height for the next login.
type Open = { window: any, part: Part, last: Place, isOwn: boolean, isKept: boolean }
local FRAME = 19 -- around the content of corelib's windows, above and below
local windows: { [string]: Open } = {} -- by the name of the part in it

local function hasColumn(name: string): boolean
	for _, sides in { leftSide, rightSide } do
		for _, side in sides do
			if side.name == name then
				return true
			end
		end
	end
	return false
end

local open: (part: Part, place: Place, isRefused: boolean?) -> ()

local function onClose(its: Open)
	local part, last = its.part, its.last
	if windows[part.name] ~= its then
		return -- the client has closed it
	end
	windows[part.name] = nil
	if its.isOwn or pcall(client.close, part.name) then
		-- One that others have pushed out gave up what it could before; the client's own open with that height the next time.
		local height = its.window.height - FRAME
		if its.isKept and not last.isMinimized and height ~= last.height then
			client.remember(part.name, { height = height })
		end
		places.forget(part, false)
	else
		-- It needs a press for that: the client still has it.
		local place: any = table.clone(last)
		place.x, place.y = its.window.x, its.window.y
		open(part, place, true)
	end
end

-- Where it was, and from then on it is kept where it is.
local function settle(its: Open, isRefused: boolean?)
	local window, part, place = its.window, its.part, its.last
	windows[part.name] = its
	window:onPlace(function(now)
		its.last = now
		if its.isKept then
			client.remember(part.name, now)
		end
		places.note(its.part, now)
	end)
	window:onClose(function()
		onClose(its)
	end)

	if place.isMinimized then
		window:minimize()
	end
	local column = place.column
	if column and not hasColumn(column) then
		column = nil -- the module that added it is gone
	end
	-- One that floated without "Floating Windows" when the modules began anew does so until the columns are laid out.
	local mayFloat = part.canFloat or isStarting
	-- In a column without room for it a refused one would close another, or at once itself again.
	if (place.isFloating and mayFloat) or (isRefused and (place.isFloating or corelib.room(column or "right") < window.least)) then
		window:float(place.x or 0, place.y or 0, place.width)
	elseif column and (part.isForced or corelib.room(column) >= window.least) then
		window:dock(column, if isRefused then place.index else places.index(part, column))
	else
		window:dock()
	end
end

function open(part: Part, place: Place, isRefused: boolean?)
	local window = corelib.window({
		id = part.name,
		title = part.title,
		titleTooltip = part.titleTooltip,
		icon = part.icon,
		height = place.height or part.height,
		minHeight = part.minHeight,
		maxHeight = part.maxHeight,
		width = place.width,
		canFloat = part.canFloat,
		hasUp = part.hasUp,
	})
	window.root:setClass("of-mod", string.sub(part.name, 1, 4) == "mod-")
	ui.create("part", window.content):setAttribute("name", part.name)
	window:onUp(function()
		client.press(part.name, "up")
	end)
	settle({ window = window, part = part, last = place, isOwn = false, isKept = true }, isRefused)
end

-- "Floating Windows" is off now, so one that floats goes back. Where no column has room for it, it stays: no other has to close.
local function putBack(window: any)
	for _, side in { rightSide, leftSide } do
		for _, column in side do
			local room = corelib.room(column.name)
			if room >= window.least and room ~= math.huge then -- it is laid out
				window:dock(column.name)
				return
			end
		end
	end
end

local function haveOtherLimits(one: Part?, other: Part): boolean
	return one == nil or one.minHeight ~= other.minHeight or one.maxHeight ~= other.maxHeight
end

local function setCanFloat(window: any, canFloat: boolean)
	window:setCanFloat(canFloat)
	if not canFloat and window.column == nil then
		putBack(window)
	end
end

local function change(its: Open, part: Part)
	local window, before = its.window, its.part
	its.part = part
	window:setTitle(part.title, part.titleTooltip)
	window:setUp(part.hasUp)
	if part.icon ~= before.icon then
		window:setIcon(part.icon)
	end
	if haveOtherLimits(before, part) then
		window:setLimits(part.minHeight, part.maxHeight, true) -- the client says when it gets lower
	end
	if part.height ~= before.height then
		window:setHeight(part.height)
	end
	if part.canFloat ~= before.canFloat then
		setCanFloat(window, part.canFloat)
	end
end

-- ---- The windows that other modules make themselves ----

local PANEL = { minimap = true, status = true, inventory = true, buttons = true }
local CLIENTS = { map = true, console = true, battle = true, vip = true, skills = true, trade = true, ["npc-trade"] = true } -- the others

-- The module whose code has called the function that calls this one.
local function callingModule(): string?
	local own = debug.info(1, "s")
	for level = 2, 20 do
		local file = debug.info(level, "s")
		if file == nil then
			break
		elseif file ~= own and file ~= "[C]" then
			return string.match(file, "^[^/]+")
		end
	end
	return nil
end

local function isClients(name: string): boolean
	return PANEL[name] or CLIENTS[name] or string.match(name, "^bag%-%d") ~= nil or string.match(name, "^mod%-%d") ~= nil
end

local function showWindow(window: any, place: Place?, isRefused: boolean?)
	local id = if type(window) == "table" then window.id else nil
	if type(id) ~= "string" or type(window.dock) ~= "function" then
		error("window must be a window of corelib with an id", 2)
	elseif not utf8.len(id) then
		error("the window's id must be valid UTF-8", 2)
	elseif windows[id] then
		error(`there is a window "{id}" already`, 2)
	elseif isClients(id) and (client.claimedBy(id) or "") ~= callingModule() then
		error(`"{id}" is a name of the client's windows`, 2)
	end
	local key = places.keyOf(id)
	local part: any = { name = id, key = key, canFloat = options.get("floatingWindows"), isForced = true, place = place }
	window:setCanFloat(part.canFloat)
	local last = places.of(part)
	if last.height then
		window:setHeight(last.height)
	end
	settle({ window = window, part = part, last = last, isOwn = true, isKept = key == id }, isRefused)
end

options.onChange(function(name, now)
	for _, its in if name == "floatingWindows" then windows else {} do
		if its.isOwn then
			its.part = table.clone(its.part)
			its.part.canFloat = now
			setCanFloat(its.window, now)
		end
	end
end)

-- ---- What the client tells ----

-- Under these numbers the client has its own four in Patella.ini, for the next login.
local function keepPanel()
	local order = panel.order()
	for index, name in order do
		if PANEL[name] then
			client.remember(name, { index = index })
		end
	end
	places.notePanel(order)
end

type RowOptions = { name: string, element: Element, height: number, index: number? }

-- Gives back why there can't be one more.
local function addRow(its: RowOptions): string?
	local wanted = if places.hasPanelPlace(its.name) then nil else its.index
	local isGood, problem = pcall(panel.add, its.name, its.element, its.height, places.panelIndex(its.name, panel.order()), wanted, keepPanel)
	if not isGood then
		return tostring(problem)
	end
	places.notePanel(panel.order())
	layOut(false)
	return nil
end

client.onOpen(function(part)
	if part.name == "map" then
		map = part
		isSaved = isStarting
		places.begin(isSaved)
		for _, its in windows do
			if its.isOwn and its.last.isFloating ~= nil then
				places.note(its.part, its.last) -- it is there already: its module didn't wait
			end
		end
	elseif part.name == "console" then -- the client's own, where it has one
		ui.create("part", consoleElement):setAttribute("name", part.name)
		showConsole(part :: any)
		return
	elseif PANEL[part.name] then
		local element = ui.create("part", rows)
		element:setAttribute("name", part.name)
		local problem = addRow({ name = part.name, element = element, height = part.height })
		if problem then
			error(problem)
		end
		return
	else
		open(part, places.of(part))
		return
	end
	layOut(false)
end)

client.onChange(function(part)
	local its = windows[part.name]
	if its then
		change(its, part)
	elseif part.name == "map" then
		-- Without "Don't stretch" it may be higher than before, but only gets so with the next change. As it was it comes when the
		-- client's window gets the size that it has.
		local isAnew = map == nil or part.maxHeight <= map.maxHeight or part.minHeight ~= map.minHeight
		map = part
		layOut(isAnew)
	elseif part.name == "console" then
		local isAnew = console == nil or console.minHeight ~= part.minHeight
		console = part :: any
		layOut(isAnew)
	elseif PANEL[part.name] then
		if panel.change(part.name, part.height) then
			layOut(true)
		end
	end
end)

client.onClose(function(name)
	local its = windows[name]
	if its then
		windows[name] = nil
		its.window:close()
		places.forget(its.part, true)
		return
	elseif name == "map" then
		places.finish()
		map, isLaidOut = nil, false
	elseif name == "console" then
		consoleElement.text = ""
		hideConsole()
		return
	else
		panel.remove(name)
	end
	layOut(false)
end)

-- ---- The rows that other modules make themselves ----

type PanelRow = { setHeight: (height: number) -> (), remove: () -> () }

local function isSide(value: any): boolean
	return type(value) == "number" and value >= 0 and value <= 100000 and value % 1 == 0
end

local function isHeight(value: any): boolean
	return type(value) == "number" and value >= 1 and value <= 100000
end

local function isRow(element: any): boolean
	local isGood, isIts = pcall(function()
		return type(element) == "userdata" and element:isThere() and element:parent() == rows
	end)
	return isGood and isIts
end

-- A module may take its row's element away itself, and nobody tells.
local watching: Connection? = nil
local function addOwnRow(its: RowOptions): string?
	watching = watching or timers.every(100, function()
		panel.layOut()
		if map and panel.height() ~= panelHeight then
			layOut(false)
		end
	end)
	return addRow(its)
end

local function addPanelRow(options: RowOptions): PanelRow
	if type(options) ~= "table" then
		error("options must be a table", 2)
	end
	local name, element, itsHeight, index = options.name, options.element, options.height, options.index
	if type(name) ~= "string" or name == "" or #name > 200 or not utf8.len(name) then
		error("name must be a text of 1 to 200 bytes, valid UTF-8", 2)
	elseif not isHeight(itsHeight) then
		error("height must be a number from 1 to 100000", 2)
	elseif index ~= nil and (not isSide(index) or index == 0) then
		error("index must be a whole number from 1 on", 2)
	elseif panel.has(name) then
		error(`there is a row "{name}" already`, 2)
	elseif isClients(name) and (client.claimedBy(name) or "") ~= callingModule() then
		error(`"{name}" is a name of the client's windows`, 2)
	elseif not isRow(element) then
		error("element must be an element directly inside of panelRows", 2)
	end
	-- As this module's own: the mouse's handlers and the places that are kept are its.
	local problem = modules.call(addOwnRow, { name = name, element = element, height = itsHeight // 1, index = index })
	if problem then
		error(problem, 2)
	end
	return {
		setHeight = function(now)
			if not isHeight(now) then
				error("height must be a number from 1 to 100000", 2)
			elseif element:isThere() and panel.change(name, now // 1) then
				layOut(false)
			end
		end,
		remove = function()
			if element:isThere() then
				panel.remove(name)
				layOut(false)
			end
		end,
	}
end

-- ---- The screen ----

panel.setWidth(WIDTH - 2 * PANEL_FRAME)
corelib.column("right", rightSide[1].element)

corelib.splitter(splitter, {
	get = function()
		return mapHeight
	end,
	set = function(wanted: number)
		mapHeight = wanted
		layOut(true)
	end,
	least = function()
		return if map then map.minHeight else 0
	end,
	most = function()
		return if map and console then mostOfMap(map, console) else 0
	end,
})

local function measure()
	local box = screen:box()
	if box and (box.width ~= width or box.height ~= height) then
		mapHeight += box.height - height -- the console stays as high as it is
		width, height = box.width, box.height
		layOut(true)
	end
end
screen:on("resize", measure)
timers.after(50, function()
	isStarting = false
	for _, its in windows do
		if not its.part.canFloat and its.window.column == nil then
			putBack(its.window)
		end
	end
end)
measure()

return {
	-- The names of the columns for corelib, from the left to the right.
	columns = function(): { string }
		local names = {}
		for _, side in leftSide do
			table.insert(names, side.name)
		end
		for index = #rightSide, 1, -1 do
			table.insert(names, rightSide[index].name)
		end
		return names
	end,

	-- One more column of windows, as high as the screen, between the map and those that are there. side: "left" or "right".
	addColumn = function(name: string, side: string)
		if type(name) ~= "string" or name == "" then
			error("name must be a text", 2)
		elseif side ~= "left" and side ~= "right" then
			error(`side must be "left" or "right"`, 2)
		elseif hasColumn(name) then
			error(`there is a column "{name}" already`, 2)
		end
		local element = ui.create("div", if side == "left" then left else right)
		element:setClass("column", true)
		corelib.column(name, element)
		table.insert(if side == "left" then leftSide else rightSide, { name = name, element = element })
		modules.call(layOut, true) -- as this module's own: what it keeps is its
	end,

	-- Shows a window that you have made with corelib.window, and keeps its place: under its id it opens again in the same column,
	-- between the same others, or where it floated, as high as it was and minimized. That lasts over a save, a logout and another
	-- start of the client. "Floating Windows" of the player's options says whether it can be pulled out of its column. place: where
	-- the client has kept it, for one that you claim; its name must be the id then. No other window of the client's can lend its name.
	-- isRefused = true: it was closed and may not be, so it is there again, floating if place says so, and no other closes for it.
	showWindow = showWindow,

	-- Puts a row of your own into the panel, between the client's. Make its element directly inside of panelRows; it gets its place
	-- and its width there, and with "drag: block" in its style a button in it doesn't move the row. A row comes where one of its name
	-- stood last; a new one at index, from 1 at the top, or below the others. The mouse can move it as the others. remove
	-- takes its element away, too.
	addPanelRow = addPanelRow,
	panelRows = rows,

	-- Makes room for the console below the map, and gives back the element for it, as large as that. minHeight: the least that the
	-- player can give it. place: where the client has kept it, from client.claim; its new height is told to the client. Without a
	-- console the map has all the room. Take out of the element what you have put into it before hideConsole.
	showConsole = function(options: { minHeight: number, place: Place? }): Element
		if type(options) ~= "table" or not isHeight(options.minHeight) then
			error("minHeight must be a number from 1 to 100000", 2)
		elseif console then
			error("there is a console already", 2)
		end
		local least = options.minHeight // 1
		modules.call(showConsole, { minHeight = least, height = least, place = options.place })
		return consoleElement
	end,
	hideConsole = function()
		modules.call(hideConsole)
	end,

	-- Over the map and the columns' background, below the windows. See screen.rcss.
	layer = layer,

	-- Calls handler with the places of the map, the console and the panel on the screen: at once if there is a game, and whenever
	-- one is another.
	onLayout = function(handler: (boxes: Boxes) -> ())
		if type(handler) ~= "function" then
			error("handler must be a function", 2)
		end
		table.insert(layoutHandlers, handler)
		if told then
			modules.call(handler, told)
		end
	end,
}
