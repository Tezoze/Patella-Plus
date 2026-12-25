--!strict
-- The panel at the top right: the minimap, the bars, the inventory and the buttons, one below the other and without a frame of
-- their own. The mouse can bring them into another order, but not out of the panel.

local corelib = modules.require("corelib")

-- Heights as corelib.arrange wants them: these have only the one.
type Row = { name: string, element: Element, height: number, least: number, most: number, y: number }

local rows: { Row } = {} -- from the top
local held: Row? = nil -- the mouse has it
local width = 0

local function height(): number
	local sum = 0
	for _, row in rows do
		sum += row.height
	end
	return sum
end

local function layOut()
	local total, y = height(), 0
	for _, row in rows do
		row.y = if row == held then math.clamp(row.y, 0, total - row.height) else y
		corelib.put(row.element, 0, row.y, width, row.height)
		y += row.height
	end
end

local function order(): { string }
	local names = {}
	for index, row in rows do
		names[index] = row.name
	end
	return names
end

local function setHeight(row: Row, its: number)
	row.height, row.least, row.most = its, its, its
end

return {
	height = height,
	order = order,

	setWidth = function(its: number)
		width = its
		layOut()
	end,

	-- index: from 1 at the top; nil: below the others. onOrder: the player has brought them into another order.
	add = function(parent: Element, part: Part, index: number?, onOrder: () -> ())
		local element = ui.create("part", parent)
		element:setAttribute("name", part.name)
		local row: Row = { name = part.name, element = element, height = 0, least = 0, most = 0, y = 0 }
		setHeight(row, part.height)
		table.insert(rows, index or #rows + 1, row)

		-- Only what the part itself doesn't take, as its buttons do, comes here.
		local grip = 0
		element:on("mousedown", function(event)
			grip = event.y - row.y
		end)
		element:on("dragstart", function()
			held = row
			element:setClass("held", true)
		end)
		element:on("drag", function(event)
			row.y = math.clamp(event.y - grip, 0, height() - row.height)
			rows = corelib.arrange(height(), rows, { kind = "drag", window = row, top = row.y }).windows
			layOut()
		end)
		element:on("dragend", function()
			held = nil
			element:setClass("held", false)
			layOut()
			onOrder()
		end)
		layOut()
	end,

	-- Whether it has another height now.
	change = function(part: Part): boolean
		for _, row in rows do
			if row.name == part.name and row.height ~= part.height then
				setHeight(row, part.height)
				layOut()
				return true
			end
		end
		return false
	end,

	remove = function(name: string)
		for index, row in rows do
			if row.name == name then
				held = if held == row then nil else held
				row.element:remove()
				table.remove(rows, index)
				layOut()
				return
			end
		end
	end,
}
