--!strict
-- The screen of the game: the map and the console in the middle, at the right the panel and below it a column of windows.
-- Two more columns come with the player's options. Other modules can add some, too, and put something of their own over the map.
-- With the layout "modern" of a skin the bar that is else between the map and the console is at the right of the console.

local corelib = modules.require("corelib")
local panel = require("panel")
local places = require("places")

local WIDTH = 176 -- of a column
local SPLITTER = 5
local MAP_FRAME = 5 -- around what is seen of the world, which is 15 tiles wide and 11 high
local PANEL_FRAME = 2
local LEAST_MIDDLE = 240 -- the client draws no map that is less wide

local isModern = client.layout == "modern" -- another skin starts the modules anew
local DIVIDER = 5 -- between the console and the bar beside it
local LEAST_CHAT, MOST_CHAT = 220, 480 -- its width, until the player gives it another one
local GOOD_BAR, LEAST_BAR = 205, 100 -- of the bar beside it: it leaves the console less before it gets less than the first; below the second there is none
local FIRST_CHAT = 126 -- its height

local function idIn(root: Element, id: string): Element
	return root:find(id) :: Element
end

local page = ui.load("screen.rml")
local screen, layer, topElement = idIn(page, "screen"), idIn(page, "layer"), idIn(page, "top-row")
local left, middle, right = idIn(screen, "left"), idIn(screen, "middle"), idIn(screen, "right")
local mapElement, splitter, consoleElement = idIn(middle, "map"), idIn(middle, "splitter"), idIn(middle, "console")
local barElement, divider = idIn(middle, "under-map"), idIn(middle, "divider")
local overElement = idIn(middle, "over-console")
local besideElements = { left = idIn(middle, "beside-left"), right = idIn(middle, "beside-right") }
local gap, background = idIn(middle, "gap"), idIn(middle, "background")
local panelElement, rows = idIn(right, "panel"), idIn(right, "rows")

export type Rectangle = { x: number, y: number, width: number, height: number }
export type Boxes = { map: Rectangle, console: Rectangle, panel: Rectangle }

local width, height = 0, 0 -- of the screen without the row at the top; 0: not known yet
local topHeight = 0 -- of that row
type Console = { minHeight: number, height: number, place: Place? }
local map: Part? = nil -- while there is a game
local console: Console? = nil -- while a module makes it; else the map has its room
local isStarting = true -- what is open already is told before any timer runs
local isSaved = false -- this set of modules came while the game was open: the player has saved a file
local mapHeight = 0
local overHeight = 0 -- of the row above the console
local barHeight = 0 -- between the splitter and the console, or below the map, or beside the console; 0: there is none
local chatWidth: number? = nil -- that the player wants beside the bar
local WIDER_MAP = if isModern then "wider-map-modern" else "wider-map" -- each layout has its own
type Beside = { width: number, step: number }
local beside: { [string]: Beside } = {} -- the bars at the map's sides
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

-- What the bar takes of the map's height.
local function barTakes(): number
	return if isModern then 0 else barHeight
end

-- Between the map and the console: the splitter and the bar.
local function between(): number
	return SPLITTER + barTakes()
end

-- The console is not lower than the bar beside it.
local function leastOfConsole(itsConsole: Console): number
	local least = itsConsole.minHeight + overHeight
	return if isModern then math.max(least, barHeight) else least
end

local function mostOfMap(itsMap: Part, itsConsole: Console): number
	return math.max(height - leastOfConsole(itsConsole) - between(), itsMap.minHeight)
end

-- How wide the console is, and the bar at its right.
local function shareBelow(middleWidth: number): (number, number)
	if not isModern or barHeight == 0 then
		return middleWidth, 0
	end
	local room = middleWidth - DIVIDER
	local wanted = chatWidth or math.min(room * 2 // 5, MOST_CHAT)
	local chat = math.max(math.min(wanted, room - GOOD_BAR), LEAST_CHAT)
	if room - chat < LEAST_BAR then
		return middleWidth, 0
	end
	return chat, room - chat
end

-- The map is only as high as what is seen of the world, whose sides are always 15 to 11.
local function heightIn(itsMap: Part, room: number, itsWidth: number): number
	local seen = math.clamp((room - 2 * MAP_FRAME) * 15 // 11 + 2, 0, math.max(itsWidth - 2 * MAP_FRAME, 0))
	return math.min(seen * 11 // 15 + 2 * MAP_FRAME, itsMap.maxHeight)
end

-- What the bars at the sides get. Where the map has no room for all, they lose whole steps, the right one first.
local function besideWidths(middleWidth: number): (number, number)
	local room = math.max(middleWidth - LEAST_MIDDLE, 0)
	local function widthOf(its: Beside?): number
		local now = if its then its.width else 0
		while its and now > room do
			now -= its.step
		end
		now = math.max(now, 0)
		room -= now
		return now
	end
	local atLeft = widthOf(beside.left)
	return atLeft, widthOf(beside.right)
end

-- The console is as high as it was when the last game ended, if that leaves enough for the map.
local function firstHeights(itsMap: Part, itsConsole: Console, itsWidth: number)
	if isModern then -- the client's is that of the other layout
		local own = storage.getShared("chat-height")
		keptHeight = if type(own) == "number" and own % 1 == 0 then own else FIRST_CHAT
	else
		keptHeight = if itsConsole.place then itsConsole.place.height else nil
	end
	local least = leastOfConsole(itsConsole)
	local wanted = math.max(keptHeight or itsConsole.height, least)
	if height - wanted - between() < itsMap.minHeight then
		wanted = least
	end
	mapHeight = math.max(height - wanted - between(), itsMap.minHeight)
	local kept = if isSaved then storage.getShared("slack") else nil
	slack = if type(kept) == "number" and kept % 1 == 0 then math.clamp(kept, -1, math.max(height - mapHeight, 0)) else 0
	-- "Don't stretch" may have been switched off since: the client would now make a higher picture for it.
	if isSaved and heightIn(itsMap, mapHeight + slack, itsWidth) > mapHeight then
		slack = if heightIn(itsMap, mapHeight - 1, itsWidth) == mapHeight then -1 else 0
	end
end

-- The map gets what the console leaves, and the console what the map doesn't take of that.
local function newHeights(itsMap: Part, itsConsole: Console, itsConsoleHeight: number, itsWidth: number)
	local room = math.clamp(height - itsConsoleHeight - between(), itsMap.minHeight, mostOfMap(itsMap, itsConsole))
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
	local atLeft, atRight = besideWidths(middleWidth)
	local mapWidth = middleWidth - atLeft - atRight
	if itsConsole == nil then
		mapHeight = heightIn(itsMap, math.max(height - barHeight, itsMap.minHeight), mapWidth)
		slack = math.max(height - barHeight - mapHeight, 0)
	elseif not isLaidOut then
		isLaidOut = true
		firstHeights(itsMap, itsConsole, mapWidth)
		isAnew = not isSaved
	end
	if isAnew and itsConsole then
		newHeights(itsMap, itsConsole, height - between() - mapHeight, mapWidth)
	end
	local below = if itsConsole then mapHeight + between() else height
	local now = math.max(height - below, 0)
	if itsConsole then
		local kept = math.max(now, leastOfConsole(itsConsole) - 1) -- one less by the rounding of the map's height
		if kept ~= keptHeight then
			keptHeight = kept
			if isModern then
				pcall(storage.setShared, "chat-height", kept) -- there may be no room for it
			else
				client.remember("console", { height = kept })
			end
		end
	end
	corelib.put(middle, leftWidth, 0, middleWidth, height)
	corelib.put(mapElement, atLeft, 0, mapWidth, mapHeight + slack) -- the splitter is over it
	corelib.put(besideElements.left, 0, 0, atLeft, mapHeight)
	corelib.put(besideElements.right, middleWidth - atRight, 0, atRight, mapHeight)
	corelib.put(gap, atLeft, mapHeight + slack, mapWidth, math.max(-slack, 0))
	corelib.put(background, 0, -mapHeight - slack, mapWidth, mapHeight) -- its tiles begin at the top of the screen
	corelib.put(splitter, 0, mapHeight, middleWidth, if itsConsole then SPLITTER else 0)
	local consoleWidth, barWidth = middleWidth, 0
	if isModern and itsConsole then
		consoleWidth, barWidth = shareBelow(middleWidth)
		corelib.put(barElement, middleWidth - barWidth, below, barWidth, if barWidth > 0 then now else 0)
		corelib.put(divider, consoleWidth, below, middleWidth - consoleWidth - barWidth, if barWidth > 0 then now else 0)
	else
		corelib.put(barElement, 0, below - barHeight, middleWidth, barHeight)
		corelib.put(divider, 0, 0, 0, 0)
	end
	local over = if itsConsole then math.min(overHeight, now) else 0
	corelib.put(overElement, 0, below, consoleWidth, over)
	corelib.put(consoleElement, 0, below + over, consoleWidth, now - over)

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
		map = { x = leftWidth + atLeft, y = topHeight, width = mapWidth, height = mapHeight },
		console = { x = leftWidth, y = topHeight + below, width = consoleWidth, height = now },
		panel = { x = width - WIDTH, y = topHeight, width = WIDTH, height = framed },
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

-- ---- The map beside the player's columns and bars ----

-- A map that gets narrower gets lower, too, and each new height is rounded. It is as high as before when the columns and bars go, if
-- nobody has changed it since: also at another start. The heights are with the bar's: it comes later than the map.
local function wantedMap(): number
	local now = mapHeight + barTakes()
	local kept: any = storage.getShared(WIDER_MAP)
	return if type(kept) == "table" and type(kept.height) == "number" and kept.now == now then kept.height else now
end

-- What a bar takes and gives back is the map's: the console stays as high as it is.
local function layOutAnew(itsBarHeight: number)
	if not isLaidOut then
		barHeight = itsBarHeight
		return layOut(true)
	end
	local wanted = wantedMap()
	barHeight = itsBarHeight
	mapHeight = wanted - barTakes()
	layOut(true)
	local now = mapHeight + barTakes()
	pcall(storage.setShared, WIDER_MAP, if wanted ~= now then { height = wanted, now = now } else nil) -- there may be no room for it
end

-- ---- The bars ----

-- The mouse gives the console another width.
do
	local kept = storage.getShared("chat-width")
	chatWidth = if type(kept) == "number" and kept == kept then kept else nil
	local grip = 0
	divider:on("mousedown", function(event)
		local box = consoleElement:box()
		grip = if box then event.x - box.width else 0
	end)
	divider:on("drag", function(event)
		chatWidth = math.floor(math.max(event.x - grip, LEAST_CHAT))
		layOut(false)
	end)
	divider:on("dragend", function()
		chatWidth = if told then told.console.width else chatWidth -- its box may be the one before the last move
		pcall(storage.setShared, "chat-width", chatWidth) -- there may be no room for it
	end)
end

type BarSide = "below" | "left" | "right"

local function changeBar(its: { side: BarSide, size: number, step: number })
	if its.side == "below" then
		layOutAnew(its.size)
	else
		beside[its.side] = if its.size > 0 then { width = its.size, step = its.step } else nil
		layOutAnew(barHeight) -- it makes the map narrower, as a column
	end
end

local function hasBar(side: BarSide): boolean
	return if side == "below" then barHeight > 0 else beside[side] ~= nil
end

local function elementOfBar(side: BarSide): Element
	return if side == "below" then barElement else besideElements[side]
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

-- ---- The columns of the player's options ----

-- The first one stays longer where the screen gets too narrow for both.
local SIDES = {
	{ option = "leftSidePanel", name = "left-panel", list = leftSide, parent = left },
	{ option = "rightSidePanel", name = "right-panel", list = rightSide, parent = right },
}

local function addSide(name: string, list: { Side }, parent: Element)
	local element = ui.create("div", parent)
	element:setClass("column", true)
	corelib.column(name, element)
	table.insert(list, { name = name, element = element })
end

-- A window goes where there is room. Without any it floats, also where it may not be pulled out: no other has to close.
local function removeSide(name: string, list: { Side })
	for _, id in corelib.order(name) do
		local its = windows[id]
		if its then
			local window = its.window
			for _, column in { "right", "left-panel", "right-panel" } do
				if window.column and window.column.name == name and column ~= name and hasColumn(column) and corelib.room(column) >= window.least then
					window:dock(column)
				end
			end
		end
	end
	for index, side in list do
		if side.name == name then
			corelib.removeColumn(name)
			table.remove(list, index)
			side.element:remove()
			break
		end
	end
end

-- Whether there is another one now, or one less.
local function changeSides(): boolean
	local count = 0 -- of those that others have added, and the first
	for _, list in { leftSide, rightSide } do
		for _, side in list do
			count += if side.name == "left-panel" or side.name == "right-panel" then 0 else 1
		end
	end
	local isAnother = false
	for _, its in SIDES do
		local isWanted = options.get(its.option :: any) and (width == 0 or width - (count + 1) * WIDTH >= LEAST_MIDDLE)
		count += if isWanted then 1 else 0
		if isWanted ~= hasColumn(its.name) then
			isAnother = true
			if isWanted then
				addSide(its.name, its.list, its.parent)
			else
				removeSide(its.name, its.list)
			end
		end
	end
	return isAnother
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
	if (name == "leftSidePanel" or name == "rightSidePanel") and changeSides() then
		layOutAnew(barHeight)
	end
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

local function checkSide(side: BarSide?): BarSide
	if side ~= nil and side ~= "below" and side ~= "left" and side ~= "right" then
		error(`side must be "below", "left" or "right"`, 3)
	end
	return side or "below"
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
		changeSides()
		layOut(true)
	end
end
changeSides()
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
		if side == "left" then
			addSide(name, leftSide, left)
		else
			addSide(name, rightSide, right)
		end
		changeSides() -- there may be no room for the player's own now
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

	-- A bar of your own beside the map. side: "below", the default: as wide as the middle, between the map and the console, and it
	-- stays there when the player moves the console's edge; with the layout "modern" it is at the console's right, as wide as that leaves; "left" or "right": as high as the map. size: its height, or its width at a
	-- side. step: where the map has no room for all of a bar at its side, that gets as many steps less as it takes, down to nothing.
	-- Gives the element for it, which is empty. resizeBar gives it another size. hideBar takes out what you have put into it.
	showBar = function(size: number, side: BarSide?, step: number?): Element
		local at = checkSide(side)
		if not isHeight(size) then
			error("size must be a number from 1 to 100000", 2)
		elseif step ~= nil and not isHeight(step) then
			error("step must be a number from 1 to 100000", 2)
		elseif hasBar(at) then
			error("there is a bar already", 2)
		end
		modules.call(changeBar, { side = at, size = size // 1, step = (step or size) // 1 })
		return elementOfBar(at)
	end,
	resizeBar = function(size: number, side: BarSide?)
		local at = checkSide(side)
		if not isHeight(size) then
			error("size must be a number from 1 to 100000", 2)
		elseif not hasBar(at) then
			error("there is no bar", 2)
		end
		local its = if at == "below" then nil else beside[at]
		modules.call(changeBar, { side = at, size = size // 1, step = if its then its.step else 1 })
	end,
	hideBar = function(side: BarSide?)
		local at = checkSide(side)
		elementOfBar(at).text = ""
		modules.call(changeBar, { side = at, size = 0, step = 1 })
	end,

	-- A row above the console, as wide and as high as that; the console gives the room. 0: there is none. Gives the element for it.
	showOverConsole = function(size: number): Element
		if size ~= 0 and not isHeight(size) then
			error("size must be a number from 0 to 100000", 2)
		end
		modules.call(function()
			overHeight = size // 1
			overElement:setStyle("display", if overHeight > 0 then "block" else "none")
			layOut(isLaidOut)
		end)
		return overElement
	end,

	-- A row over the whole width, above all else, as high as that; 0: there is none. Gives the element for it.
	showTop = function(size: number): Element
		if size ~= 0 and not isHeight(size) then
			error("size must be a number from 0 to 100000", 2)
		end
		modules.call(function()
			topHeight = size // 1
			topElement:setStyle("height", `{topHeight}px`)
			screen:setStyle("top", `{topHeight}px`) -- it hears of its new height
		end)
		return topElement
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
