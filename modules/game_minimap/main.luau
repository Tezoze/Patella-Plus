--!strict
-- The row of the panel with the map of where you have been, as the client's own one showed it. The page is minimap.rml. The client draws
-- the map in <minimap>, around the place "at" or around you where that is empty; a click in it walks there, and the right button opens
-- the menu of its marks.

local interface: any = modules.require("game_interface")

local NAME = "minimap" -- the client's for this row
local HEIGHT = 117
local STEP = 24 -- half pixels that a scroll goes, which are so many fields at the least zoom
local LAST, LOWEST = 65535, 15 -- of the world

-- What an earlier version or a hand has written there may be anything.
local function keptZoom(): number
	local kept = storage.getShared("zoom")
	return if kept == 1 or kept == 2 or kept == 4 or kept == 8 then kept :: number else 2
end

local zoom = keptZoom()
local at: { x: number, y: number, z: number }? = nil -- where the player looks, or nil: around you
local data = ui.data({ zoom = zoom, at = "" })

local function look(x: number, y: number, z: number)
	local its = { x = math.clamp(x, 0, LAST), y = math.clamp(y, 0, LAST), z = math.clamp(z, 0, LOWEST) }
	at = its
	data.at = `{its.x},{its.y},{its.z}`
end

local function centre()
	at = nil
	data.at = ""
end

local function move(x: number, y: number, floors: number)
	if game.isInside then
		local from = at or player.position
		look(from.x + x, from.y + y, from.z + floors)
	end
end

local function scroll(x: number, y: number)
	move(x * STEP // zoom, y * STEP // zoom, 0)
end

local function setZoom(now: number)
	if now >= 1 and now <= 8 then
		zoom = now
		data.zoom = now
		pcall(storage.setShared, "zoom", now) -- there may be no room for it
	end
end

local function zoomIn()
	setZoom(zoom * 2)
end

local function zoomOut()
	setZoom(zoom // 2)
end

local actions = {
	scroll = scroll, centre = centre, zoomIn = zoomIn, zoomOut = zoomOut,
	floor = function(floors: number)
		move(0, 0, floors)
	end,
}

local row: { setHeight: (height: number) -> (), remove: () -> () }? = nil -- while the game is open

-- Another screen may have no place for it.
if interface.addPanelRow then
	client.claim(NAME, function(isOpen)
		if row then
			row.remove()
			row = nil
		end
		if isOpen then
			centre()
			local element = ui.load("minimap.rml", { parent = interface.panelRows, data = data, actions = actions })
			row = interface.addPanelRow({ name = NAME, element = element, height = HEIGHT })
		end
	end)
	-- Who walks on wants to see where.
	player.onPosition(centre)
	game.onEnter(centre)

	local function bind(key: string, label: string, act: () -> ())
		keys.bind(key, label, function()
			if row then
				act()
			end
		end)
	end
	bind("Alt+Home", "Zoom out", zoomOut)
	bind("Alt+End", "Zoom in", zoomIn)
	bind("Alt+PageUp", "Show higher floor", function() move(0, 0, -1) end)
	bind("Alt+PageDown", "Show lower floor", function() move(0, 0, 1) end)
	bind("Alt+Up", "Scroll north", function() scroll(0, -1) end)
	bind("Alt+Down", "Scroll south", function() scroll(0, 1) end)
	bind("Alt+Left", "Scroll west", function() scroll(-1, 0) end)
	bind("Alt+Right", "Scroll east", function() scroll(1, 0) end)
else
	print("this screen has no place for the minimap: it gives no addPanelRow")
end

return {}
