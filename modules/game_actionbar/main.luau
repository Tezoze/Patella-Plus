--!strict
-- The action bars: slots for items and texts, each with a key of its own if the player gives it one. Three bars can stand between the
-- map and the console (or at its right, with the layout "modern"), three left and three right of the map; an option shows each. A bar has 50 slots, and the arrows at its ends and
-- the mouse wheel bring those that have no room. An item is dragged onto a slot, or chosen with the crosshair; all else is in the menu
-- of the slot's right click. A padlock locks all bars, as an option does, and another option shows the keys. Each character has its
-- own slots. The keys of a bar work while it is shown, also those of the slots that have no room.

local interface: any = modules.require("game_interface")
local console: any = modules.require("game_console")

local NAME = "slots" -- in storage
local PITCH = 36 -- of the slots and of the bars, as in bar.rcss
local EDGE = 2 -- before the first slot, and beside the first bar
local BEFORE, AFTER = 18, 35 -- the arrows, and at the end the padlock
local EACH = 50 -- slots of a bar
local BARS = 9

type How = "crosshair" | "self" | "target"
type Slot = { item: number?, how: How?, text: string?, isSent: boolean?, key: string? }

local HOWS: { { how: How, text: string, tooltip: string } } = {
	{ how = "crosshair", text = "Use with Crosshairs", tooltip = "Use with crosshairs" },
	{ how = "target", text = "Use on Target", tooltip = "Use on the creature you attack" },
	{ how = "self", text = "Use on Yourself", tooltip = "Use on yourself" },
}

-- The first versions have no hotkeys for items. There a click uses one where it lies, but a key only starts the crosshair.
local hasItemKeys = game.has("itemHotkeys")

local slots: { [number]: Slot } = {}
local connections: { [number]: Connection } = {} -- of the keys
local first: { number } = table.create(BARS, 0) -- slots of each bar that are before those seen
local dragged: number? = nil
local isLocked, hasKeys = options.get("actionBarLocked"), options.get("actionBarKeys")
local typed = ui.data({ text = "", isSent = true })
local chosen = ui.data({ name = "", key = "", note = "", isFree = true }) -- of the hotkey's window
local dialog: Window? = nil

type Side = {
	name: string, -- game_interface's
	from: number, -- its first bar
	root: Element?, -- while a bar is shown
	bars: { number }, -- that are shown
	count: number, -- of the slots of a bar that have room
	data: any,
}
local function newSide(name: string, from: number): Side
	return { name = name, from = from, root = nil, bars = {}, count = 0, data = ui.data({ bars = {}, isLocked = false, mayLock = false }) }
end
local sides: { Side } = { newSide("below", 1), newSide("left", 4), newSide("right", 7) }

-- The slots of all bars are counted on: 1 to 50 are the first bar's, then come the second's.
local function numberOf(bar: number, index: number): number
	return (bar - 1) * EACH + index
end

local function barOf(number: number): number
	return (number - 1) // EACH + 1
end

local function nameOf(number: number): string
	local bar, index = barOf(number), (number - 1) % EACH + 1
	if bar == 1 then
		return `Slot {index}`
	elseif bar <= 3 then
		return `Bar {bar}, slot {index}`
	end
	return `{if bar <= 6 then "Left" else "Right"} bar {(bar - 1) % 3 + 1}, slot {index}`
end

local function isShown(bar: number): boolean
	return options.get((if bar == 1 then "actionBar" else `actionBar{bar}`) :: any)
end

-- ---- What is shown ----

local function shortKey(key: string): string
	return (string.gsub(string.gsub(key, "Ctrl%+", "C"), "Shift%+", "S"))
end

local function tooltipOf(its: Slot): string
	local text = if isLocked then "The action bar is locked" else "Drag an item here, or right-click"
	if its.item then
		text = "Use"
		for _, one in HOWS do
			if act.needsTarget(its.item) and one.how == (its.how or "crosshair") then
				text = one.tooltip
			end
		end
	elseif its.text then
		text = `{if its.isSent then "Say" else "Write"}: {its.text}`
	end
	return if its.key then `{text} ({its.key})` else text
end

local function slotsOf(bar: number, count: number): { any }
	local all = {}
	for index = 1, count do
		local number = numberOf(bar, first[bar] + index)
		local its: Slot = slots[number] or {}
		all[index] = {
			number = number, item = its.item or 0, text = its.text or "", isSent = its.isSent == true,
			key = if its.key and hasKeys then shortKey(its.key) else "", tooltip = tooltipOf(its),
			isMarked = number == dragged,
		}
	end
	return all
end

local function show(only: Side?)
	for _, side in if only then { only } else sides do
		local all = {}
		for place, bar in side.bars do
			first[bar] = math.clamp(first[bar], 0, EACH - side.count)
			all[place] = {
				number = bar, slots = if game.isInside then slotsOf(bar, side.count) else {},
				hasBefore = first[bar] > 0, hasAfter = first[bar] + side.count < EACH,
			}
		end
		side.data.bars = all
		side.data.isLocked, side.data.mayLock = isLocked, not options.isForced("actionBarLocked")
	end
end

local function save()
	local all = {}
	for number, its in slots do
		if next(its :: any) then
			all[tostring(number)] = its -- a kept table has no holes
		end
	end
	local isKept, problem = pcall(storage.set, NAME, all)
	if not isKept then
		chat.print(`The slots can't be kept: {problem}`)
	end
	show()
end

local function read()
	slots = {}
	local kept: any = storage.get(NAME)
	for name, its in if type(kept) == "table" then kept else {} do
		local number = tonumber(name)
		if number and number % 1 == 0 and number >= 1 and number <= BARS * EACH and type(its) == "table" then
			local isItem = type(its.item) == "number" and its.item % 1 == 0 and its.item > 0 and its.item < 65536
			local isText = not isItem and type(its.text) == "string" and its.text ~= ""
			slots[number] = {
				item = if isItem then its.item else nil,
				how = if isItem and (its.how == "self" or its.how == "target") then its.how else nil,
				text = if isText then its.text else nil,
				isSent = if isText then its.isSent == true else nil,
				key = if type(its.key) == "string" then its.key else nil,
			}
		end
	end
end

-- ---- What a slot does ----

-- Without the place in this file.
local function tell(problem: any)
	chat.print((string.gsub(tostring(problem), "^.-:%d+: ", "")))
end

local function say(its: Slot)
	local text = its.text :: string
	local key = chats.current()
	if not its.isSent then
		console.write(text)
		chats.openLine()
	elseif key then
		local rest = chats.send(key, text)
		if rest and rest ~= "" then
			console.write(rest)
		end
	end
end

local function useItem(its: Slot, isKey: boolean)
	local item = its.item :: number
	if act.needsTarget(item) then
		if hasItemKeys and its.how == "self" then
			act.useOn(item, "self")
		elseif hasItemKeys and its.how == "target" and player.target then
			act.useOn(item, "target")
		else
			act.crosshair(item)
		end
	elseif hasItemKeys then
		act.use(item)
	elseif isKey then
		chat.print("In this version of the game a key can't use this item: click the slot.")
	else
		act.useInPlace(item)
	end
end

local function use(number: number, isKey: boolean)
	local its = slots[number]
	if its == nil or not game.isInside then
		return
	end
	local isDone, problem = true, nil :: any
	if its.item then
		isDone, problem = pcall(useItem, its, isKey)
	elseif its.text then
		isDone, problem = pcall(say, its)
	end
	if not isDone then
		tell(problem)
	end
end

-- ---- The keys ----

local function unbind(number: number)
	if connections[number] then
		connections[number]:stop()
		connections[number] = nil
	end
end

local function bind(number: number): string?
	unbind(number)
	local key = if slots[number] then slots[number].key else nil
	if key == nil or not isShown(barOf(number)) then
		return nil
	end
	local isBound, its = pcall(keys.bind, key, `Action bar: {nameOf(number)}`, function()
		use(number, true)
	end)
	if not isBound then
		return tostring(its)
	end
	connections[number] = its
	return nil
end

local function setKey(number: number, key: string?)
	local its: Slot = slots[number] or {}
	local before = its.key
	local other: number? = nil -- that has the key now
	for index, one in slots do
		if key and index ~= number and one.key == key then
			other = index
			unbind(index)
		end
	end
	slots[number] = its
	its.key = key
	local problem = bind(number)
	if problem then
		its.key = before
		bind(number)
		if other then
			bind(other)
		end
		tell(problem)
	elseif other then
		slots[other].key = nil
	end
	save()
end

-- A window shows the key that is pressed until "Ok".
local function askKey(number: number)
	local now = if slots[number] then slots[number].key else nil
	chosen.name, chosen.key, chosen.note, chosen.isFree = nameOf(number), now or "", "", true
	local own: Window
	local wait: Connection? = nil
	local function finish(key: string?)
		if not own.isOpen then
			return
		end
		own:close()
		if wait then
			wait:stop()
		end
		if key ~= now then
			setKey(number, key)
		end
		show()
	end
	local function accept()
		if chosen.isFree then
			finish(if chosen.key ~= "" then chosen.key :: any else nil)
		end
	end
	local function choose(key: string)
		chosen.key, chosen.note, chosen.isFree = key, "", true
		for index, its in slots do
			if its.key == key then
				chosen.note = if index == number then "" else `{nameOf(index)} has this hotkey now. It will be moved here.`
				return
			end
		end
		local problem = keys.problem(key)
		if problem then
			chosen.note, chosen.isFree = `This hotkey can't be used: {problem}.`, false
		end
	end
	local function listen()
		wait = keys.next(function(key)
			if not own.isOpen then
				return
			end
			listen()
			if key == "Return" then
				accept()
			else
				choose(key)
			end
		end)
	end
	own = ui.dialog("key.rml", chosen, {
		accept = accept,
		clear = function()
			finish(nil)
		end,
	}, { name = "key", width = 300, height = 142 })
	dialog = own
	own:onClose(function()
		if wait then
			wait:stop()
		end
	end)
	listen()
end

-- ---- What is in a slot ----

-- The key stays the slot's.
local function put(number: number, its: Slot)
	its.key = if slots[number] then slots[number].key else nil
	slots[number] = its
	save()
end

local function swap(one: number, other: number)
	local first: Slot = slots[one] or {}
	local second: Slot = slots[other] or {}
	first.key, second.key = second.key, first.key
	slots[one], slots[other] = second, first
	save()
end

local function hasHows(item: number?): boolean
	return item ~= nil and hasItemKeys and act.needsTarget(item)
end

local function howEntries(number: number): { any }
	local entries: { any } = {}
	for _, one in HOWS do
		table.insert(entries, { one.text, function()
			local its = slots[number]
			if its and its.item then
				put(number, { item = its.item, how = one.how })
			end
		end })
	end
	return entries
end

-- What needs a target asks how at once, and until the player answers it is used with crosshairs.
local function putItem(number: number, item: number, mayAsk: boolean)
	if item < 100 then
		return -- a creature
	end
	put(number, { item = item })
	if mayAsk and hasHows(item) then
		pcall(ui.menu, howEntries(number))
	end
end

local function askText(number: number)
	local its: Slot = slots[number] or {}
	typed.text, typed.isSent = its.text or "", its.text == nil or its.isSent == true
	local own: Window
	local function done()
		if not own.isOpen then
			return
		end
		own:close()
		local text = string.match(typed.text :: any, "^%s*(.-)%s*$") or ""
		if text ~= "" then
			put(number, { text = text, isSent = typed.isSent == true })
		end
	end
	own = ui.dialog("text.rml", typed, {
		done = done,
		entered = function(isReturn)
			if isReturn then
				done()
			end
		end,
	}, { name = "text", width = 240, height = 92 })
	dialog = own
end

local function menu(number: number)
	if isLocked then
		return
	end
	local its: Slot = slots[number] or {}
	local entries: { any } = {}
	if hasHows(its.item) then
		entries = howEntries(number)
		table.insert(entries, "-")
	end
	table.insert(entries, { if its.item then "Change Item" else "Assign Item", function()
		ui.pickTarget(function(target)
			if target.item then
				putItem(number, target.item.id, true)
			end
		end)
	end })
	table.insert(entries, { if its.text then "Edit Text" else "Assign Text", function()
		askText(number)
	end })
	table.insert(entries, { if its.key then "Edit Hotkey" else "Assign Hotkey", function()
		askKey(number)
	end })
	if its.item or its.text then
		table.insert(entries, "-")
		table.insert(entries, { "Clear Slot", function()
			put(number, {})
		end })
	end
	ui.menu(entries)
end

-- ---- The bars ----

local function sideOf(bar: number): Side
	return sides[(bar - 1) // 3 + 1]
end

local function move(bar: number, by: number)
	first[bar] = math.clamp(first[bar] + by, 0, EACH - sideOf(bar).count)
	show(sideOf(bar))
end

local function slotAt(x: number, y: number): number?
	for _, side in sides do
		local box = if side.root then side.root:box() else nil
		if box and x >= box.x and x < box.x + box.width and y >= box.y and y < box.y + box.height then
			local along, across = x - box.x, y - box.y
			if side.name ~= "below" then
				along, across = across, along
			end
			local index, bar = (along - BEFORE - EDGE) // PITCH + 1, side.bars[(across - EDGE) // PITCH + 1]
			return if bar and index >= 1 and index <= side.count then numberOf(bar, first[bar] + index) else nil
		end
	end
	return nil
end

local function measure(side: Side)
	local box = if side.root then side.root:box() else nil
	local length = if box == nil then 0 elseif side.name == "below" then box.width else box.height
	local now = math.clamp((length - BEFORE - EDGE - AFTER) // PITCH, 0, EACH)
	if now ~= side.count then
		side.count = now
		show(side)
	end
end

local function begin()
	if game.isInside then
		read()
		for number in slots do
			local problem = bind(number)
			if problem then
				tell(problem)
			end
		end
	end
	show()
end

local function finish()
	for number in table.clone(connections) do
		unbind(number)
	end
	slots, dragged = {}, nil
	show()
end

local function load(side: Side, parent: Element)
	local root = ui.load("bar.rml", {
		parent = parent, data = side.data,
		actions = {
			use = function(number: number)
				use(number, false)
			end,
			menu = menu,
			drop = function(number: number, item: number)
				if not isLocked then
					putItem(number, item, true)
				end
			end,
			move = move,
			page = function(bar: number, way: number)
				move(bar, way * side.count)
			end,
			lock = function()
				options.set("actionBarLocked", not isLocked)
			end,
		},
	})
	side.root = root
	root:setClass("down", side.name ~= "below")
	root:on("resize", function()
		measure(side)
	end)
	root:on("dragstart", function(event)
		local number = slotAt(event.x, event.y)
		local its = if number then slots[number] else nil
		dragged = if its and not isLocked and (its.item or its.text) then number else nil
		show()
	end)
	root:on("dragend", function(event)
		local from, to = dragged, slotAt(event.x, event.y)
		dragged = nil
		if from and to and from ~= to then
			swap(from, to)
		else
			show()
		end
	end)
	measure(side)
end

-- The bars that the options want at this side.
local function changeSide(side: Side)
	local bars = {}
	for bar = side.from, side.from + 2 do
		if isShown(bar) then
			table.insert(bars, bar)
		end
	end
	if table.concat(bars, " ") == table.concat(side.bars, " ") then
		return
	end
	side.bars = bars
	local size = #bars * PITCH + EDGE
	if #bars == 0 then
		side.root, side.count = nil, 0
		interface.hideBar(side.name)
	elseif side.root then
		interface.resizeBar(size, side.name)
	else
		load(side, interface.showBar(size, side.name, PITCH))
	end
	show(side)
end

-- Another screen may have no place for them.
if interface.showBar then
	for _, side in sides do
		changeSide(side)
	end
	begin()
	options.onChange(function(name, now)
		if name == "actionBarLocked" then
			isLocked, dragged = now, nil
			show()
		elseif name == "actionBarKeys" then
			hasKeys = now
			show()
		elseif string.match(name, "^actionBar%d?$") then
			local bar = tonumber(string.match(name, "%d")) or 1
			changeSide(sideOf(bar))
			for index = 1, EACH do
				local number = numberOf(bar, index)
				local problem = bind(number) -- or not any more
				if problem then
					tell(problem)
				end
			end
			if not now and dialog and dialog.isOpen then
				dialog:close()
			end
		end
	end)
	game.onEnter(function()
		finish()
		begin()
	end)
	game.onLeave(finish)
else
	print("this screen has no place for the action bars: it gives no showBar")
end

return {}
