--!strict
-- How the windows of a column share its height. Only arithmetic: layout.luau puts what comes out on the screen.

-- All heights are in pixels, frame included. least and most: how low and how high the window can be; both are the height of
-- the title bar while it is minimised. height may be above most: that has become lower since. Such a window is cut when it is given
-- a height here, whichever, or when the column has another one.
export type Window = { read height: number, read least: number, read most: number }

export type Change =
	{ kind: "new", window: Window, index: number? } -- it comes in at this place from the top, or below the others
	| { kind: "size", window: Window, height: number } -- it is to have this height
	| { kind: "drag", window: Window, top: number } -- the mouse holds it there

-- windows: from the top to the bottom; heights: theirs, in the same order; closed: those that have no room any more, and
-- lastHeights: what they had left when they closed.
export type Result = { windows: { Window }, heights: { number }, closed: { Window }, lastHeights: { number } }

type Row = { window: Window, height: number }

local function freeHeight(column: number, rows: { Row }): number
	for _, row in rows do
		column -= row.height
	end
	return column
end

-- From the bottom up, each gives what it can, until nothing is missing.
local function lower(rows: { Row }, missing: number)
	for index = #rows, 1, -1 do
		local row = rows[index]
		if missing > 0 and row.height > row.window.least then
			local before = row.height
			row.height = math.min(before - math.min(before - row.window.least, missing), row.window.most)
			missing -= before - row.height
		end
	end
end

-- What one has given up goes to those below it, from the bottom up.
local function raise(rows: { Row }, above: number, free: number)
	for index = #rows, above + 1, -1 do
		local row = rows[index]
		if free > 0 then
			local taken = math.min(row.window.most - row.height, free) -- one that is cut gives some more
			row.height += taken
			free -= taken
		end
	end
end

-- From the top down: where the column ends in the middle of a window, it gets lower, or closes when it can't.
local function fit(column: number, rows: { Row }, closed: { Row }): { Row }
	local kept = {}
	for _, row in rows do
		if row.height > column and row.window.least > column then
			table.insert(closed, row)
		else
			if row.height > column then
				row.height = math.min(column, row.window.most)
			end
			column -= row.height
			table.insert(kept, row)
		end
	end
	return kept
end

-- From the bottom up: each gets lower for the new one, or closes when that isn't enough. It takes no more than it needs at
-- least, but all that is free. One that needs more than the whole column ends below it, until the column's height changes: by then
-- others may have made room, such as the inventory for a trade.
local function makeRoom(column: number, rows: { Row }, window: Window, index: number?, closed: { Row })
	local free = freeHeight(column, rows)
	while rows[1] and free < window.least do
		local row = rows[#rows]
		local left = math.max(row.height - (window.least - free), row.window.least)
		local given = row.height - math.min(left, row.window.most)
		if free + given < window.least then
			table.insert(closed, row)
			table.remove(rows)
			free += row.height
			row.height -= given
		else
			row.height -= given
			free += given
		end
	end
	table.insert(rows, math.min(index or math.huge, #rows + 1), { window = window, height = math.max(math.min(window.height, window.most, free), window.least) })
end

-- The dragged one changes places with each neighbour whose middle it has passed.
local function drag(rows: { Row }, from: number, top: number)
	local row = rows[from]
	local bottom = top + row.height
	local place = 0 -- of the upper edge that it has in the column
	for index = 1, from - 1 do
		place += rows[index].height
	end
	local index = from
	while index > 1 and top < place - rows[index - 1].height + rows[index - 1].height // 2 do
		place -= rows[index - 1].height
		rows[index], rows[index - 1] = rows[index - 1], row
		index -= 1
	end
	while index < #rows and bottom > place + row.height + rows[index + 1].height // 2 do
		place += rows[index + 1].height
		rows[index], rows[index + 1] = rows[index + 1], row
		index += 1
	end
end

-- windows: those in the column, from the top; it changes nothing in them. Without a change only the column has another height.
local function arrange(column: number, windows: { Window }, change: Change?): Result
	local rows: { Row } = {}
	local changed = 0
	for index, window in windows do
		rows[index] = { window = window, height = window.height }
		if change ~= nil and window == change.window then
			changed = index
		end
	end
	local closed: { Row } = {}
	if change == nil then
		-- One after the other gives up what it has above most, and all are fitted each time: so one can close for the height that another
		-- below it is about to give up.
		for _, row in table.clone(rows) do
			if table.find(rows, row) == nil then
				break
			end
			row.height = math.min(row.height, row.window.most)
			rows = fit(column, rows, closed)
		end
	elseif change.kind == "new" then
		makeRoom(column, rows, change.window, change.index, closed)
	elseif change.kind == "drag" then
		drag(rows, changed, change.top)
	else
		local row = rows[changed]
		local before = row.height
		row.height = math.max(math.min(change.height, row.window.most, column), row.window.least)
		if change.height > before then
			lower(rows, -freeHeight(column, rows))
		elseif change.height < before then
			raise(rows, changed, before - row.height)
		end
		rows = fit(column, rows, closed)
	end

	local result: Result = { windows = {}, heights = {}, closed = {}, lastHeights = {} }
	for index, row in rows do
		result.windows[index] = row.window
		result.heights[index] = row.height
	end
	for index, row in closed do
		result.closed[index] = row.window
		result.lastHeights[index] = row.height
	end
	return result
end

return arrange
