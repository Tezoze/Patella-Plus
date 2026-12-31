--!strict
-- The row of the panel with the map of where you have been, as the client's own one showed it. The page is minimap.rml. The client draws
-- the map in <minimap>, around the place "at" or around you where that is empty; a click in it walks there, and the right button opens
-- the menu of its marks. Ctrl+Shift+M opens the map over the whole window: full.luau.

local hotkeys: any = modules.require("game_hotkeys")
local interface: any = modules.require("game_interface")

local full = require("full")
local newView = require("view")

local NAME = "minimap" -- the client's for this row
local HEIGHT = 117

local view = newView("zoom", 2)
local actions = { scroll = view.scroll, centre = view.centre, zoomIn = view.zoomIn, zoomOut = view.zoomOut, floor = view.floor }

local row: { setHeight: (height: number) -> (), remove: () -> () }? = nil -- while the game is open

-- Another screen may have no place for it.
if interface.addPanelRow then
	client.claim(NAME, function(isOpen)
		if row then
			row.remove()
			row = nil
			full.close()
		end
		if isOpen then
			view.centre()
			local element = ui.load("minimap.rml", { parent = interface.panelRows, data = view.data, actions = actions })
			row = interface.addPanelRow({ name = NAME, element = element, height = HEIGHT })
		end
	end)
	-- Who walks on wants to see where.
	player.onPosition(view.centre)
	game.onEnter(view.centre)

	-- act: what it does with the map that the player has before them.
	local function bind(key: string, label: string, act: (its: typeof(view)) -> ())
		keys.bind(key, label, function()
			if row then
				act(if full.isOpen() then full.view else view)
			end
		end)
	end
	bind("Alt+Home", "Zoom out", function(its) its.zoomOut() end)
	bind("Alt+End", "Zoom in", function(its) its.zoomIn() end)
	bind("Alt+PageUp", "Show higher floor", function(its) its.floor(-1) end)
	bind("Alt+PageDown", "Show lower floor", function(its) its.floor(1) end)
	bind("Alt+Up", "Scroll north", function(its) its.scroll(0, -1) end)
	bind("Alt+Down", "Scroll south", function(its) its.scroll(0, 1) end)
	bind("Alt+Left", "Scroll west", function(its) its.scroll(-1, 0) end)
	bind("Alt+Right", "Scroll east", function(its) its.scroll(1, 0) end)
	bind("Ctrl+Shift+M", "Full map", function()
		if full.isOpen() then
			full.close()
		else
			full.open()
		end
	end)
	if hotkeys.onEscape then -- another module of the keys may have none
		hotkeys.onEscape(function(): boolean
			local wasOpen = full.isOpen()
			full.close()
			return wasOpen
		end)
	end
else
	print("this screen has no place for the minimap: it gives no addPanelRow")
end

return {}
