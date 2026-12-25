--!strict
-- What modules.require("corelib") gives: the windows of the client, the columns they stand in, and the edges that the mouse moves.
-- style.rcss is the look of all this, and of every page that a module or a mod shows.

local layout = require("layout")
local newWindow = require("window")

export type Window = newWindow.Window

return {
	-- See window.luau for the options, and for what the window can do.
	window = newWindow,

	-- The box of the element is a column with this name.
	column = function(name: string, element: Element)
		if layout.findColumn(name) then
			error(`there is a column "{name}" already`, 2)
		end
		layout.addColumn(name, element)
	end,

	-- The free height of that column.
	room = function(name: string): number
		local column = layout.findColumn(name)
		if column == nil then
			error(`there is no column "{name}"`, 2)
		end
		return math.max(layout.freeHeight(column), 0)
	end,

	-- See splitter.luau.
	splitter = require("splitter"),
}
