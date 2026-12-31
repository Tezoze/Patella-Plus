--!strict
-- What modules.require("corelib") gives: the windows and dialogs of the client, the columns the windows stand in, and the edges that the mouse moves.
-- style.rcss is the look of all this, and of every page that a module or a mod shows.

local arrange = require("column")
local layout = require("layout")
local newWindow = require("window")

local dialog = require("dialog")
local form = require("form")

export type Window = newWindow.Window
export type Dialog = dialog.Dialog
export type Form = form.Form

-- "Floating Windows" of the player's options is for these, too.
local alone: { [any]: boolean } = {}
options.onChange(function(name, now)
	if name == "floatingWindows" then
		for window in alone do
			window:setCanFloat(now)
		end
	end
end)

return {
	-- See window.luau for the options, and for what the window can do.
	window = newWindow,

	-- Shows a window that stands for one of the client's and has its name as id, on a screen without game_interface's showWindow.
	-- That keeps no places: at least the height is kept.
	showAlone = function(window: Window)
		alone[window] = true
		window:onClose(function()
			alone[window] = nil
		end)
		window:onPlace(function(now)
			client.remember(window.id :: string, { height = now.height })
		end)
		if not pcall(window.dock :: any, window) then
			window:float(0, 0) -- it has no column
		end
	end,

	-- The box of the element is a column with this name.
	column = function(name: string, element: Element)
		if layout.findColumn(name) then
			error(`there is a column "{name}" already`, 2)
		end
		layout.addColumn(name, element)
	end,

	-- Its element isn't one any more. A window that is still in it floats from then on.
	removeColumn = function(name: string)
		local column = layout.findColumn(name)
		if column == nil then
			error(`there is no column "{name}"`, 2)
		end
		for _, window in table.clone(column.windows) do
			layout.float(window, window.x, window.y)
		end
		layout.removeColumn(column)
		layout.tell({})
	end,

	-- The free height of that column. math.huge: it isn't laid out yet, and its windows wait.
	room = function(name: string): number
		local column = layout.findColumn(name)
		if column == nil then
			error(`there is no column "{name}"`, 2)
		end
		return if column.isMeasured then math.max(layout.freeHeight(column), 0) else math.huge
	end,

	-- The ids of the windows in that column, from the top. "" is one without an id.
	order = function(name: string): { string }
		local column = layout.findColumn(name)
		if column == nil then
			error(`there is no column "{name}"`, 2)
		end
		local ids = {}
		for index, window in column.windows do
			ids[index] = window.id or ""
		end
		return ids
	end,

	-- See splitter.luau, column.luau and put.luau.
	splitter = require("splitter"),
	arrange = arrange,
	put = require("put"),

	-- See shortened.luau.
	shortened = require("shortened"),

	-- See dialog.luau and form.luau: the window for a question of the client, and what stands in it.
	dialog = dialog,
	form = form,

	-- See asks.luau: for the module that shows some kinds of them.
	asks = require("asks"),
}
