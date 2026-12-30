--!strict
-- The outfit: which one, and the colours of its four parts. From 8.00 on the server gives a list with names and addons, and before
-- that the numbers of the first and the last one.

local corelib = modules.require("corelib")

type Outfit = { type: number, name: string?, addons: number, size: number? }
type Layout = {
	width: number, height: number,
	picture: number, -- its frame
	parts: number, colors: number, -- where they begin
	text: { x: number, y: number },
	name: { x: number, y: number }?, boxes: number?,
	previous: { x: number, y: number, class: string?, text: string? }?,
	next: { x: number, y: number, class: string?, text: string? },
}

local COLUMNS, STEP = 19, 13
local ATTRIBUTES = { "head", "body", "legs", "feet" }

local LAYOUTS: { [string]: Layout } = {
	range = { width = 384, height = 133, picture = 68, parts = 81, colors = 137, text = { x = 0, y = 105 }, next = { x = 13, y = 72, text = "Next" } },
	list = {
		width = 413, height = 227, picture = 92, parts = 105, colors = 167, text = { x = 105, y = 105 }, name = { x = 0, y = 96 }, boxes = 153,
		previous = { x = 0, y = 120, text = "Prev." }, next = { x = 49, y = 120, text = "Next" },
	},
	arrows = {
		width = 461, height = 251, picture = 140, parts = 153, colors = 215, text = { x = 153, y = 105 }, name = { x = 24, y = 144 }, boxes = 177,
		previous = { x = 0, y = 144, class = "game-outfit-previous" }, next = { x = 120, y = 144, class = "game-outfit-next" },
	},
}

ui.load("outfit.rml"):remove() -- its styles stay

local function open(question: any): any
	local values = question.values
	local list: { Outfit }? = values.list
	local layout = LAYOUTS[if list == nil then "range" elseif values.hasArrows then "arrows" else "list"]
	local now, addons, part = values.type, values.addons, 1
	local colors: { number } = table.clone(values.colors)

	local dialog = corelib.dialog({
		title = values.title, width = layout.width, height = layout.height,
		buttons = { { id = "ok", text = "Ok", key = "Return" }, { id = "cancel", text = "Cancel", key = "Escape" } },
		onButton = question.answer,
	})
	local onBox: (name: string) -> ()
	local form = corelib.form(dialog.content, function(name: string)
		onBox(name)
	end)
	local frame = ui.load("outfit.rml", { parent = dialog.content })
	frame:setStyle("width", `{layout.picture}px`)
	frame:setStyle("height", `{layout.picture}px`)
	local picture = frame:find("outfit") :: Element
	local name = if layout.name then form:text({ x = layout.name.x, y = layout.name.y, width = 92, height = 20, text = "", class = "game-outfit-name" }) else nil

	-- Its place in the list, where one may stand more than once.
	local at = 0
	local function wear(type_: number)
		now, at = type_, 0
		for index, outfit in list or {} do
			if outfit.type == now and at == 0 then
				at = index
			end
		end
	end
	wear(now)
	local function place(size: number, corner: number)
		picture:setStyle("left", `{corner}px`)
		picture:setStyle("top", `{corner}px`)
		picture:setStyle("width", `{size}px`)
		picture:setStyle("height", `{size}px`)
	end

	local boxes: { any } = {}
	local partButtons: { any } = {}
	local colorButtons: { any } = {}
	local pressedColor = 0
	local function show()
		local outfit = if list then list[at] else nil
		if outfit then
			-- As large as the client has always drawn it: only its own pixels, and a bit of room at the lower right.
			local room, own = layout.picture - 2, outfit.size or 0
			local size = if values.hasArrows then own * 2 else own * room // 64
			place(size, room - size - if values.hasArrows then 32 else 16)
			if name then
				name.text = outfit.name or ""
			end
			for index, box in boxes do
				local may = bit32.btest(outfit.addons, bit32.lshift(1, index - 1))
				box.setUsable(may)
				box.set(may and bit32.btest(addons, bit32.lshift(1, index - 1)))
			end
			addons = bit32.band(addons, outfit.addons)
		else
			place(layout.picture - 18, 8)
		end
		picture:setAttribute("type", now)
		picture:setAttribute("addons", addons)
		for index, attribute in ATTRIBUTES do
			picture:setAttribute(attribute, colors[index])
		end
		for index, button in partButtons do
			button.setPressed(index == part)
		end
		if colorButtons[pressedColor] then
			colorButtons[pressedColor].setPressed(false)
		end
		pressedColor = colors[part] + 1
		if colorButtons[pressedColor] then
			colorButtons[pressedColor].setPressed(true)
		end
	end
	local function change()
		show()
		question.note()
	end
	function onBox()
		addons = 0
		for index, box in boxes do
			if box.get() then
				addons += bit32.lshift(1, index - 1)
			end
		end
		change()
	end
	local function go(by: number)
		if list then
			at = (at - 1 + by) % #list + 1
			now = list[at].type
		else
			now += by
			if now > values.last then
				now = values.first
			end
		end
		change()
	end

	local previous, following = layout.previous, layout.next
	if previous then
		form:button({ x = previous.x, y = previous.y, id = "previous", class = previous.class, text = previous.text, tooltip = if previous.class then "Previous outfit" else nil, onClick = function()
			go(-1)
		end })
	end
	form:button({ x = following.x, y = following.y, id = "next", class = following.class, text = following.text, tooltip = if following.class then "Next outfit" else nil, onClick = function()
		go(1)
	end })
	for index, text in values.parts do
		partButtons[index] = form:button({ x = layout.parts, y = (index - 1) * 24, id = `part-{index}`, text = text, onClick = function()
			part = index
			show()
		end })
	end
	for index, color in values.palette do
		local button = form:button({
			x = layout.colors + (index - 1) % COLUMNS * STEP, y = (index - 1) // COLUMNS * STEP, id = `color-{index - 1}`, class = "game-outfit-color",
			onClick = function()
				colors[part] = index - 1
				change()
			end,
		})
		button.element:setStyle("background-color", color)
		colorButtons[index] = button
	end
	if layout.boxes then
		for index = 1, 3 do
			boxes[index] = form:check({ name = `addon-{index}`, x = 0, y = layout.boxes + (index - 1) * 26, width = layout.picture, text = `Addon {index}` })
		end
	end
	form:text({ x = layout.text.x, y = layout.text.y, width = layout.width - layout.text.x, height = 70, text = values.text })
	show()

	return {
		dialog = dialog,
		values = function()
			return { type = now, colors = colors, addons = addons }
		end,
		fill = function(kept: any)
			wear(kept.type)
			addons, colors = kept.addons, table.clone(kept.colors)
			show()
		end,
	}
end

local show = corelib.asks({ outfit = open })
dialogs.claim("outfit", function(asked)
	show(asked)
end)
