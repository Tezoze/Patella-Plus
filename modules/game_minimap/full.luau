--!strict
-- The map over the whole window, full.rml: the left button pulls it and a click walks there, the wheel zooms at the mouse, and the right
-- button opens the menu of its marks. It stays where the player has pulled it while they walk.

local newView = require("view")

local CLICK = 3 -- pixels: up to so many the client takes it for a click

local view = newView("full-zoom", 2)
local page: Element? = nil -- while it is open
local map: Element? = nil

local full = { view = view }

function full.isOpen(): boolean
	return page ~= nil
end

function full.close()
	if page then
		page:remove()
		page, map = nil, nil
	end
end

-- The fields between the middle of the map and that place on the screen.
local function fieldsTo(x: number, y: number): (number, number)
	local box = if map then map:box() else nil
	if box == nil then
		return 0, 0
	end
	return (x - box.x - box.width / 2) * 2 / view.zoom, (y - box.y - box.height / 2) * 2 / view.zoom
end

-- What is under the mouse stays there.
local function wheel(turn: number, x: number, y: number)
	local acrossBefore, downBefore = fieldsTo(x, y)
	local isNearer = turn < 0
	if view.setZoom(if isNearer then view.zoom * 2 else view.zoom // 2) and (isNearer or view.at) then
		local across, down = fieldsTo(x, y)
		view.move(math.round(acrossBefore - across), math.round(downBefore - down), 0)
	end
end

local function listen(its: Element)
	local fromX, fromY = 0, 0
	local start: { x: number, y: number, z: number }? = nil
	local isPulled = false
	its:on("mousedown", function(event)
		fromX, fromY = event.x, event.y
		start = view.at or player.position
		isPulled = false
	end)
	its:on("drag", function(event)
		local x, y = event.x - fromX, event.y - fromY
		isPulled = isPulled or math.abs(x) > CLICK or math.abs(y) > CLICK
		if isPulled and start then
			view.look(start.x - math.round(x * 2 / view.zoom), start.y - math.round(y * 2 / view.zoom), start.z)
		end
	end)
end

local actions = {
	scroll = view.scroll, centre = view.centre, zoomIn = view.zoomIn, zoomOut = view.zoomOut, floor = view.floor, wheel = wheel,
	close = full.close,
}

function full.open()
	if page == nil then
		view.centre()
		page = ui.load("full.rml", { data = view.data, actions = actions })
		map = (page :: Element):find("full-minimap")
		listen(map :: Element)
	end
end

return full
