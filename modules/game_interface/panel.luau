--!strict
-- The panel at the top right: the minimap, the bars, the inventory, the buttons and the rows of other modules, one below the other
-- and without a frame of their own. The mouse can bring them into another order, but not out of the panel.

local corelib = modules.require("corelib")

-- Heights as corelib.arrange wants them: these have only the one. wanted: the place that its module asked for, until the player
-- moves a row.
type Row = { name: string, element: Element, height: number, least: number, most: number, y: number, wanted: number? }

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

-- A row whose module has taken its element away is gone.
local function sweep()
	for index = #rows, 1, -1 do
		if not rows[index].element:isThere() then
			held = if held == rows[index] then nil else held
			table.remove(rows, index)
		end
	end
end

local function layOut()
	sweep()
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

local function find(name: string): number?
	sweep()
	for index, row in rows do
		if row.name == name then
			return index
		end
	end
	return nil
end

-- What has come since may have moved those that want a place.
local function putWanted()
	local wanting: { Row } = {}
	local before: { [Row]: number } = {} -- who wants the same place as another stays above or below it
	for index = #rows, 1, -1 do
		if rows[index].wanted then
			before[rows[index]] = index
			table.insert(wanting, table.remove(rows, index) :: Row)
		end
	end
	table.sort(wanting, function(one, other)
		if one.wanted ~= other.wanted then
			return (one.wanted :: number) < (other.wanted :: number)
		end
		return before[one] < before[other]
	end)
	local last = 0
	for _, row in wanting do
		last = math.min(math.max(row.wanted :: number, last + 1), #rows + 1)
		table.insert(rows, last, row)
	end
end

return {
	height = height,
	order = order,
	layOut = layOut,

	setWidth = function(its: number)
		width = its
		layOut()
	end,

	has = function(name: string): boolean
		return find(name) ~= nil
	end,

	-- index: from 1 at the top. wanted: the same, but it stays there also when others come. onOrder: the player has brought them
	-- into another order.
	add = function(name: string, element: Element, itsHeight: number, index: number, wanted: number?, onOrder: () -> ())
		local row: Row = { name = name, element = element, height = 0, least = 0, most = 0, y = 0, wanted = wanted }
		setHeight(row, itsHeight)

		-- Only what the part itself doesn't take, as its buttons do, comes here. First, because it may fail.
		local grip = 0
		element:on("mousedown", function(event)
			grip = event.y - row.y
		end)
		element:on("dragstart", function()
			if not table.find(rows, row) then
				return -- it was refused: not all of its handlers could be connected
			end
			held = row
			element:setClass("held", true)
		end)
		element:on("drag", function(event)
			if held ~= row then
				return
			end
			row.y = math.clamp(event.y - grip, 0, height() - row.height)
			rows = corelib.arrange(height(), rows, { kind = "drag", window = row, top = row.y }).windows
			layOut()
		end)
		element:on("dragend", function()
			if held ~= row then
				return
			end
			held = nil
			element:setClass("held", false)
			for _, other in rows do
				other.wanted = nil
			end
			layOut()
			onOrder()
		end)

		table.insert(rows, math.min(index, #rows + 1), row)
		putWanted()
		layOut()
	end,

	-- Whether it has another height now.
	change = function(name: string, itsHeight: number): boolean
		local index = find(name)
		if index == nil or rows[index].height == itsHeight then
			return false
		end
		setHeight(rows[index], itsHeight)
		layOut()
		return true
	end,

	remove = function(name: string)
		local index = find(name)
		if index then
			rows[index].element:remove() -- and with it the row
			layOut()
		end
	end,
}
