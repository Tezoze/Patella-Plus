--!strict
-- The windows of the open bags and all other containers, as the client's own ones showed them. The page is bag.rml. The server opens
-- and fills them, the client keeps what is in them and knows what the mouse does with an item: it takes and drops, uses and looks at
-- what has the attribute "slot", here "bag-0:1" for the first place of the first bag, and "bag-0" for the space around the places.

local corelib = modules.require("corelib")
local interface = modules.require("game_interface")

local ROW = 37 -- the height of four places beside each other
local AROUND = 7 -- above and below them
local LEAST = 41
local FOOTER = 20 -- what has pages has the buttons for them below

type Bag = { window: any, data: any, opening: number, isEnding: boolean }
local bags: { [string]: Bag } = {} -- by the client's name of the window, such as "bag-0"
local waiting: { [string]: Place | false } = {} -- of those that the client opened before the game was known
local isKnown = game.isInside

local function current(name: string): Container?
	return if isKnown then containers.get(tonumber(string.sub(name, 5)) :: number) else nil
end

local function heightFor(places: number, bag: Container): number
	return math.max((places + 3) // 4 * ROW + AROUND, LEAST) + if bag.pages > 0 then FOOTER else 0
end

local function leastFor(bag: Container): number
	return LEAST + if bag.pages > 0 then FOOTER else 0
end

-- The places from the first on, the empty ones, too.
local function slotsOf(name: string, bag: Container): { any }
	local slots = {}
	for index = 1, math.max(bag.capacity, #bag.items) do
		local item = bag.items[index]
		slots[index] = {
			name = `{name}:{index}`, id = if item then item.id else 0, count = if item then item.data else 0,
		}
	end
	return slots
end

local function refresh(name: string, bag: Container)
	local its = bags[name]
	local window = its.window
	its.data.slots, its.data.page, its.data.pages = slotsOf(name, bag), bag.page, bag.pages
	window:setTitle(bag.name)
	window:setIcon(bag.icon)
	window:setUp(bag.hasUp)
	window:setLimits(leastFor(bag), heightFor(math.max(bag.capacity, #bag.items), bag), true)
	if its.opening ~= bag.opening then
		-- Another bag in the same window: a new page is at its top.
		its.opening = bag.opening
		window.content.text = ""
		ui.load("bag.rml", {
			parent = window.content, data = its.data,
			actions = {
				turn = function(button: string)
					client.press(name, button)
				end,
			},
		})
	end
end

-- isRefused: it was closed, but the server's bag is still open.
local function open(name: string, place: Place?, isRefused: boolean?)
	local bag = current(name)
	if bag == nil then
		waiting[name] = place or false
		return
	elseif bags[name] then
		refresh(name, bag)
		return
	end
	local window: any = corelib.window({
		id = name, title = bag.name, icon = bag.icon, hasUp = bag.hasUp,
		height = if place and place.height then place.height else heightFor(#bag.items, bag),
		minHeight = leastFor(bag), maxHeight = heightFor(math.max(bag.capacity, #bag.items), bag),
		canFloat = options.get("floatingWindows"),
	})
	local its: Bag = { window = window, data = ui.data({ name = name, slots = {}, page = 0, pages = 0 }), opening = -1, isEnding = false }
	bags[name] = its
	refresh(name, bag)
	window:onUp(function()
		client.press(name, "up")
	end)
	local function onClose()
		bags[name] = nil
		if not its.isEnding and not pcall(client.close, name) and current(name) then
			-- That needs a press, unless another window wants the room. Floating it pushes no other window out.
			open(name, { isFloating = true, x = window.x, y = window.y } :: any, true)
		end
	end
	;(interface.showWindow or corelib.showAlone)(window, place, isRefused)
	if window.isClosed then
		onClose()
	else
		window:onClose(onClose)
	end
end

client.claim("bags", function(isOpen, place, name)
	if isOpen then
		open(name, place)
		return
	end
	waiting[name] = nil
	local its = bags[name]
	if its then
		its.isEnding = true
		its.window:close()
	end
end)

containers.onChange(function(bag)
	local name = `bag-{bag.number}`
	if bags[name] then
		refresh(name, bag)
	end
end)

game.onEnter(function()
	isKnown = true
	for name, place in table.clone(waiting) do
		waiting[name] = nil
		open(name, if place then place else nil)
	end
end)
-- Those that are open when the game ends stay as they are, behind the box that says why.
game.onLeave(function()
	isKnown = false
end)

return {}
