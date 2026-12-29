--!strict
-- The VIP window: the characters of the VIP list, as the client's own one showed them. The page is vip.rml; here is what stands in
-- its rows, and what a click on one does. The client keeps the list, sorts it, and hides who is offline if the player wants that.

local corelib = modules.require("corelib")
local interface = modules.require("game_interface")

local NAME = "vip" -- the client's for this window
local ROW = 16 -- its height
local BELOW = 10 -- pixels below the last row
local LEAST = 38 -- the height of a scroll bar
local NAME_WIDTH = 132
local DOUBLE_CLICK = 500 -- milliseconds

type Row = { id: string, name: string, tooltip: string, icon: string, isOnline: boolean, isNew: boolean }

local data = ui.data({ rows = {}, top = 0, height = 0 })
local shown: { Row } = {} -- as the page has it
local list: Element? = nil -- while the window is open
local window: any = nil
local isKnown = game.isInside -- outside of the game there is no list

local function contentHeight(count: number): number
	return count * ROW + BELOW
end

-- ---- The list ----

local function rowOf(vip: Vip, its: Element): Row
	local name, tooltip = corelib.shortened(its, vip.name, NAME_WIDTH)
	return {
		id = string.format("%d", vip.id), -- all its digits
		name = name, tooltip = tooltip,
		icon = if vip.icon > 0 then `skin(vip-{vip.icon})` else "none",
		isOnline = vip.isOnline, isNew = vip.isNew,
	}
end

local function isSame(rows: { Row }, others: { Row }): boolean
	if #rows ~= #others then
		return false
	end
	for index, row in rows do
		for name, value in row :: any do
			if (others[index] :: any)[name] ~= value then
				return false
			end
		end
	end
	return true
end

-- The page is only touched where a row is another.
local function refresh()
	local its = list
	if its == nil or not isKnown then
		return
	end
	local rows: { Row } = {}
	for index, vip in vips.all() do
		rows[index] = rowOf(vip, its)
	end
	if not isSame(rows, shown) then
		data.rows = rows
		data.top = #rows * ROW
		data.height = contentHeight(#rows)
		shown = rows
	end
end

-- ---- What a click does ----

local function vipOf(id: string): Vip?
	for _, vip in if isKnown then vips.all() else {} do
		if string.format("%d", vip.id) == id then
			return vip
		end
	end
	return nil -- it may have gone just now
end

-- Two presses on one character are a double click, not two on one row: between them the list may have changed. The chat opens with the
-- release of the second, which must be on that character, too: a press doesn't let a module act.
local pressed: string? = nil -- once, a moment ago
local pressedTwice: string? = nil
local forgetting: Connection? = nil

local function forget()
	if forgetting then
		forgetting:stop()
	end
	pressed, pressedTwice, forgetting = nil, nil, nil
end

local actions = {
	press = function(id: string)
		local isSecond = pressed == id
		forget()
		if isSecond then
			pressedTwice = id
		else
			pressed = id
			forgetting = timers.after(DOUBLE_CLICK, forget)
		end
	end,
	release = function(id: string)
		local vip = if pressedTwice == id then vipOf(id) else nil
		pressedTwice = nil
		if vip then
			act.openPrivateChat(vip.name)
		end
	end,
	-- "": on the free space.
	menu = function(id: string)
		if not isKnown then
			return
		end
		local vip = vipOf(id)
		local isOpened, problem = pcall(ui.vipMenu, if vip then vip.id else nil)
		if not isOpened and not string.find(tostring(problem), "another menu or dialog is open", 1, true) then
			error(problem, 0)
		end
	end,
}

-- ---- The window ----

local connections: { Connection } = {} -- while it is open

local function open(place: Place?)
	if window or not pcall(client.setOpen, NAME, true) then
		return -- the game is over already
	end
	local number = if isKnown then #vips.all() else 0
	shown, data.rows, data.top, data.height = {}, {}, 0, BELOW
	window = corelib.window({
		id = NAME, title = "VIP", icon = "icon-vip",
		file = "vip.rml", data = data, actions = actions,
		height = if place and place.height then place.height else contentHeight(number), minHeight = LEAST,
		canFloat = options.get("floatingWindows"),
	})
	window:onClose(function()
		for _, connection in connections do
			connection:stop()
		end
		forget()
		connections, window, list = {}, nil, nil
		client.setOpen(NAME, false)
	end)
	local its = window.content:find("list") :: Element
	list = its
	-- Before it has a size no text has a width.
	table.insert(connections, its:on("resize", refresh))
	table.insert(connections, vips.onChange(refresh))
	;(interface.showWindow or corelib.showAlone)(window, place)
	refresh()
end

client.claim(NAME, function(isOpen, place)
	if isOpen then
		open(place)
	elseif window then
		window:close()
	end
end)

game.onEnter(function()
	isKnown = true
	refresh()
end)
-- A window that is open when the game ends keeps its rows, behind the box that says why.
game.onLeave(function()
	isKnown = false
end)

return {}
