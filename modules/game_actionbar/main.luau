--!strict
-- The action bar, between the map and the console: slots for items and texts, each with a key of its own if the player gives it one. An
-- item is dragged onto a slot, or chosen with the crosshair; all else is in the menu of the slot's right click. The option "Action Bar"
-- shows it, another locks it, and one shows the keys. Each character has its own slots.

local interface: any = modules.require("game_interface")
local console: any = modules.require("game_console")

local NAME = "slots" -- in storage
local HEIGHT, PITCH = 38, 36 -- as in bar.rcss
local MOST = 50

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
local bar: Element? = nil -- while it is shown
local count = 0 -- of the slots that have room
local dragged: number? = nil
local isLocked, hasKeys = options.get("actionBarLocked"), options.get("actionBarKeys")
local data = ui.data({ slots = {} })
local typed = ui.data({ text = "", isSent = true })
local chosen = ui.data({ number = 0, key = "", note = "", isFree = true }) -- of the hotkey's window
local dialog: Window? = nil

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

local function show()
	local all = {}
	if bar and game.isInside then
		for number = 1, count do
			local its: Slot = slots[number] or {}
			all[number] = {
				number = number, item = its.item or 0, text = its.text or "", isSent = its.isSent == true,
				key = if its.key and hasKeys then shortKey(its.key) else "", tooltip = tooltipOf(its),
				isMarked = number == dragged,
			}
		end
	end
	data.slots = all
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
		if number and number % 1 == 0 and number >= 1 and number <= MOST and type(its) == "table" then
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
	if key == nil then
		return nil
	end
	local isBound, its = pcall(keys.bind, key, `Action bar, slot {number}`, function()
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
	chosen.number, chosen.key, chosen.note, chosen.isFree = number, now or "", "", true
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
				chosen.note = if index == number then "" else `Slot {index} has this hotkey now. It will be moved here.`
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

-- ---- The bar ----

local function slotAt(x: number, y: number): number?
	local box = if bar then bar:box() else nil
	if box == nil or y < box.y or y >= box.y + box.height then
		return nil
	end
	local number = (x - box.x - 2) // PITCH + 1
	return if number >= 1 and number <= count then number else nil
end

local function measure()
	local box = if bar then bar:box() else nil
	local now = if box then math.clamp((box.width - 2) // PITCH, 0, MOST) else 0
	if now ~= count then
		count = now
		show()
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

local function open()
	local root = ui.load("bar.rml", {
		parent = interface.showBar(HEIGHT), data = data,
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
		},
	})
	bar = root
	root:on("resize", measure)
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
	measure()
	begin()
end

local function close()
	finish()
	if dialog and dialog.isOpen then
		dialog:close()
	end
	bar, count = nil, 0
	interface.hideBar()
end

-- Another screen may have no place for it.
if interface.showBar then
	if options.get("actionBar") then
		open()
	end
	options.onChange(function(name, now)
		if name == "actionBar" and now ~= (bar ~= nil) then
			if now then
				open()
			else
				close()
			end
		elseif name == "actionBarLocked" then
			isLocked, dragged = now, nil
			show()
		elseif name == "actionBarKeys" then
			hasKeys = now
			show()
		end
	end)
	game.onEnter(function()
		if bar then
			finish()
			begin()
		end
	end)
	game.onLeave(finish)
else
	print("this screen has no place for the action bar: it gives no showBar")
end

return {}
