--!strict
-- What a right click opens, and the bubble of the client's help. The client says what is in them and does what is chosen.

local addParts = modules.require("client_dialogs").addParts

type Entry = { id: number, text: string?, shortcut: string?, isLine: boolean? }
type Menu = { x: number, y: number, entries: { Entry } }

local layer = ui.load("menu.rml")

local open: Element? = nil -- the menu
local number, place = 0, function() end

local function close()
	if open then
		open:remove()
		open = nil
	end
end

local function add(menu: Element, entry: Entry)
	local element = ui.create("div", menu)
	if entry.isLine then
		element:setClass("line", true)
		ui.create("div", element):setClass("inside", true)
		return
	end
	element:setClass("entry", true)
	ui.create("div", element).text = entry.text
	local shortcut = ui.create("div", element)
	shortcut:setClass("shortcut", true)
	shortcut.text = entry.shortcut or ""
	element:on("click", function()
		dialogs.answer(number, "choose", { id = entry.id })
	end)
end

local function show(asked: { number: number, values: Menu }?)
	close()
	if asked == nil then
		return
	end
	local values = asked.values
	number = asked.number
	local menu = ui.create("div", layer)
	open = menu
	menu:setClass("client-menu", true)
	menu:setStyle("opacity", 0) -- until its size is known
	for _, entry in values.entries do
		add(menu, entry)
	end
	-- At the mouse, or beside it where there is no room.
	place = function()
		local screen, box = layer:box(), menu:box()
		if screen == nil or box == nil then
			return
		end
		local x, y = values.x, values.y
		if x + box.width >= screen.width then
			x -= box.width
		end
		if y + box.height >= screen.height then
			y -= box.height
		end
		menu:setStyle("left", `{math.max(x, 0)}px`)
		menu:setStyle("top", `{math.max(y, 0)}px`)
		menu:setStyle("opacity", 1)
	end
	menu:on("resize", function()
		place()
	end)
	menu:on("click", function() -- between the entries; an entry has answered before
		dialogs.answer(number, "close")
	end)
	ui.setFront(menu)
end

local bubble: Element? = nil
local ofBubble = 0

local function help(asked: { number: number, values: any }?)
	if bubble and (asked == nil or asked.number ~= ofBubble) then
		bubble:remove()
		bubble = nil
	end
	if asked == nil then
		return
	end
	local values = asked.values
	local element = bubble
	if element == nil then
		element = ui.create("div", layer)
		element:setClass("client-help", true)
		local text = ui.create("div", element)
		text:setClass("text", true)
		addParts(text, values.parts)
		bubble, ofBubble = element, asked.number
	end
	for style, value in { left = values.x, top = values.y, width = values.boxWidth, height = values.boxHeight } do
		(element :: Element):setStyle(style, `{value}px`)
	end
end

dialogs.claim("menu", show)
dialogs.claim("help-bubble", help)
