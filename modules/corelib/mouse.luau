--!strict
-- What the mouse does with a window: it moves it, changes its size, and brings it to the front.

local layout = require("layout")
local splitter = require("splitter")

local LEAVE = 24 -- so far it has to pull a window to get it out of its column

export type Controls = { height: Element, corner: Element, bar: Element, minimize: Element, close: Element }

-- Out of the column goes towards the middle of the screen. x: where the mouse would be if the window had stayed.
local function isPulledOut(column: layout.Column, x: number, mouseX: number): boolean
	local screenWidth = layout.screenSize()
	local isAtRight = column.x + column.width / 2 > screenWidth / 2
	return (if isAtRight then x - mouseX else mouseX - x) > LEAVE
end

local function listen(window: layout.Window, controls: Controls, canFloat: boolean)
	local root, height, corner = window.root, controls.height, controls.corner
	local gripX, gripY = 0, 0 -- where in the window the mouse has pressed
	local isDoubleClick = false

	local function toFront()
		if window.column == nil then
			root:toFront()
		end
	end

	root:on("mousedown", function(event)
		gripX, gripY = event.x - window.x, event.y - window.y
		isDoubleClick = false
		toFront()
	end)
	root:on("partpress", toFront) -- a part of the client in it has taken the press

	-- ---- The place ----

	root:on("dragstart", function()
		isDoubleClick = false
		layout.hold(window, true)
		root:toFront()
	end)
	root:on("drag", function(event)
		if canFloat and window.column and isPulledOut(window.column, window.x + gripX, event.x) then
			gripX = math.min(gripX, window.floatWidth - 1)
			layout.float(window, event.x - gripX, event.y - gripY)
		end
		layout.dragTo(window, event.x - gripX, event.y - gripY)
		layout.tell({})
	end)
	-- Over a column with room for it, a floating one goes in; for this nobody else gives way.
	root:on("dragend", function(event)
		layout.letGo(window)
		local column = layout.columnAt(event.x, event.y)
		if window.column == nil and column and layout.freeHeight(column) >= window.least then
			layout.dock(window, column)
		end
		layout.tell({})
	end)

	-- ---- The size ----

	splitter(height, {
		get = function()
			return window.height
		end,
		set = function(wanted)
			layout.tell(layout.setHeight(window, wanted))
		end,
	})

	local restX, restY = 0, 0 -- from the mouse to the window's lower right corner
	corner:on("mousedown", function(event)
		restX, restY = window.x + window.width - event.x, window.y + window.height - event.y
	end)
	corner:on("drag", function(event)
		local screenWidth, screenHeight = layout.screenSize()
		window.floatWidth = math.min(event.x + restX, screenWidth) - window.x
		layout.tell(layout.setHeight(window, math.min(event.y + restY, screenHeight) - window.y))
	end)

	for _, element in { height, corner } do
		element:on("dragstart", function()
			isDoubleClick = false
			layout.hold(window, false)
		end)
		element:on("dragend", function()
			layout.letGo(window)
			layout.tell({})
		end)
	end

	-- ---- Clicks ----

	local function minimizeOrRestore()
		layout.tell(layout.setMinimized(window, window.restored == nil))
	end
	controls.minimize:on("click", minimizeOrRestore)

	-- The client lets others close for want of room in answer to a click, which comes after "doubleclick".
	for _, element in { controls.bar, height } do
		element:on("doubleclick", function()
			isDoubleClick = true
		end)
		element:on("click", function()
			if isDoubleClick then
				isDoubleClick = false
				minimizeOrRestore()
			end
		end)
	end

	controls.close:on("click", function()
		layout.remove(window)
		layout.tell({ window })
	end)
end

return listen
