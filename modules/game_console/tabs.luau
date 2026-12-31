--!strict
-- The tabs of the channels. Those that have no room are hidden at the left and at the right, and an arrow at that side brings them back.
-- The mouse can bring the tabs into another order, which the client keeps.

local corelib = modules.require("corelib")

local WIDTH, HEIGHT = 96, 18 -- of a tab
local ARROW = 18
local MARGIN = 4 -- beside its text
local LEFT, RIGHT = 18, 82 -- free beside the tabs

type Tab = { key: string, title: string, element: Element, chat: Chat }

local bar: Element, earlier: Element, later: Element
local tabs: { Tab } = {} -- in their order
local hidden = 0 -- so many at the left
local current = ""
local width = 0 -- of the console
local held: Tab? = nil -- the mouse moves it
local heldX = 0

-- ---- Which are seen ----

local function barWidth(): number
	return math.max(width - LEFT - RIGHT - (if hidden > 0 then ARROW else 0), 0)
end

local function fitting(): number
	return math.max(barWidth() // WIDTH, 1)
end

local function indexOf(key: string): number?
	for index, tab in tabs do
		if tab.key == key then
			return index
		end
	end
	return nil
end

local function isSeen(index: number): boolean
	return index > hidden and index <= hidden + fitting()
end

local function setArrow(arrow: Element, x: number, first: number, last: number)
	local isUnread, isFlashing = false, false
	for index = first, last do
		isUnread = isUnread or tabs[index].chat.isUnread
		isFlashing = isFlashing or tabs[index].chat.isFlashing
	end
	arrow:setClass("unread", isUnread)
	arrow:setClass("flashing", isFlashing)
	corelib.put(arrow, x, 0, ARROW, if first <= last then HEIGHT else 0)
end

local function layOut()
	if width == 0 then
		return -- not known yet
	end
	hidden = math.clamp(hidden, 0, math.max(#tabs - 1, 0))
	corelib.put(bar, width - RIGHT - barWidth(), 0, barWidth(), HEIGHT)
	for index, tab in tabs do
		local x = if tab == held then heldX else (index - hidden - 1) * WIDTH
		corelib.put(tab.element, x, 0, WIDTH, if isSeen(index) then HEIGHT else 0)
	end
	setArrow(earlier, LEFT, 1, hidden)
	setArrow(later, width - RIGHT, hidden + fitting() + 1, #tabs)
end

-- One that is hidden comes as the last but one of those that are seen.
local function bringBack(index: number)
	local tab = table.remove(tabs, index) :: Tab
	if index <= hidden then
		hidden -= 1
	end
	local last = math.min(hidden + fitting(), #tabs)
	local to = math.max(last, 1)
	table.insert(tabs, to, tab)
	chats.move(tab.key, to)
end

-- ---- One tab ----

local function setTitle(tab: Tab)
	local text, tooltip = corelib.shortened(bar, tab.title, WIDTH - 2 * MARGIN)
	tab.element.text = text
	tab.element:setAttribute("tooltip", tooltip)
end

local function swap(index: number, other: number)
	tabs[index], tabs[other] = tabs[other], tabs[index]
	chats.move(tabs[other].key, other)
end

local function make(chat: Chat): Tab
	local element = ui.create("div", bar)
	element:setClass("tab", true)
	local tab: Tab = { key = chat.key, title = chat.title, element = element, chat = chat }

	local grip = 0
	element:on("mousedown", function(event)
		local box = element:box()
		grip = if box then event.x - box.x else 0
		chats.show(tab.key)
	end)
	element:on("rightclick", function()
		chats.show(tab.key)
		local isOpened, problem = pcall(chats.menu, tab.key)
		if not isOpened and not string.find(tostring(problem), "another menu or dialog is open", 1, true) then
			error(problem, 0)
		end
	end)
	element:on("dragstart", function()
		held = tab
		element:setClass("held", true)
	end)
	-- It changes places with a neighbour that it covers by more than half.
	element:on("drag", function(event)
		local box, index = bar:box(), table.find(tabs, tab)
		if held ~= tab or box == nil or index == nil then
			return
		end
		heldX = math.clamp(event.x - box.x - grip, 0, math.max(barWidth() - WIDTH, 0))
		local at = (index - hidden - 1) * WIDTH
		if index > hidden + 1 and heldX < at - WIDTH / 2 then
			swap(index, index - 1)
		elseif index < #tabs and isSeen(index + 1) and heldX > at + WIDTH / 2 then
			swap(index, index + 1)
		end
		layOut()
	end)
	element:on("dragend", function()
		held = nil
		element:setClass("held", false)
		layOut()
	end)
	return tab
end

-- ---- What the console asks for ----

-- As the client has them now. A new one in front is brought into view; one that stays in front may be hidden by the arrows.
local function refresh(all: { Chat }, inFront: string)
	local before: { [string]: Tab } = {}
	for _, tab in tabs do
		before[tab.key] = tab
	end
	local isThere: { [string]: boolean } = {}
	for _, chat in all do
		isThere[chat.key] = true
	end
	local left = 0
	for index = 1, math.min(hidden, #tabs) do
		left += if isThere[tabs[index].key] then 1 else 0
	end
	hidden = left
	for key, tab in before do
		if not isThere[key] then
			held = if held == tab then nil else held
			tab.element:remove()
		end
	end
	tabs = {}
	for index, chat in all do
		local tab = before[chat.key]
		if tab == nil or tab.title ~= chat.title then
			if tab then
				tab.title = chat.title
			else
				tab = make(chat)
			end
			setTitle(tab)
		end
		tab.chat = chat
		tabs[index] = tab
	end
	if current ~= inFront then
		current = inFront
		local index = indexOf(inFront)
		if index and width > 0 and not isSeen(index) then
			bringBack(index)
		end
	end
	for _, tab in tabs do
		tab.element:setClass("active", tab.key == current)
		tab.element:setClass("unread", tab.chat.isUnread)
		tab.element:setClass("flashing", tab.chat.isFlashing)
	end
	layOut()
end

-- The one beside the one in front, behind the last one the first. The hidden ones come one after the other.
local function step(by: number)
	local index = indexOf(chats.current() or "") -- the keys may come faster than refresh
	if index == nil then
		return
	end
	local to = index + by
	if to > #tabs then
		to, hidden = 1, 0
	elseif to < 1 then
		to = #tabs
	end
	if to <= hidden then
		hidden = to - 1
	end
	while not isSeen(to) do
		hidden += 1
	end
	chats.show(tabs[to].key)
	layOut()
end

local function begin(root: Element)
	local function idIn(id: string): Element
		return root:find(id) :: Element
	end
	bar, earlier, later = idIn("tabs"), idIn("earlier"), idIn("later")
	tabs, hidden, current, width, held = {}, 0, "", 0, nil
	earlier:on("click", function()
		hidden -= 1
		layOut()
	end)
	later:on("click", function()
		hidden += 1
		layOut()
	end)
end

-- Before that no text has a width.
local function setWidth(now: number)
	local isFirst = width == 0
	width = now
	if isFirst then
		for _, tab in tabs do
			setTitle(tab)
		end
	end
	layOut()
end

return { begin = begin, refresh = refresh, step = step, setWidth = setWidth }
