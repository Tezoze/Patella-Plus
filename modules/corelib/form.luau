--!strict
-- What stands in a dialog: texts, fields, boxes, buttons and lists, each at its place in pixels. What has a name is the player's to
-- change, and values tells what it is now: text of a field, true or false of a box, and the number of the chosen one of a list or
-- of a group of round boxes, 0 for none. onChange is called when the player has changed one of them.

local check = require("check")
local put = require("put")

local LINE = 14 -- of the smooth font
local TOGETHER = 32 -- so many lines of a list are one element

type Place = { x: number, y: number, width: number, height: number? }
type Control = { set: (value: any) -> (), get: () -> any }

export type Row = string | { text: string, class: string }
export type List = {
	element: Element,
	setRows: (rows: { Row }) -> (),
	select: (index: number) -> (), -- 0: none. Nobody hears of it
	move: (by: number) -> (), -- as with a key: the player's choice
	selected: () -> number,
	edit: (most: number, onEnd: (text: string) -> ()) -> (), -- a field in the place of the chosen line, until Return or endEdit
	endEdit: () -> (),
}
export type Field = {
	element: Element,
	get: () -> string, set: (text: string) -> (),
	setUsable: (isUsable: boolean) -> (),
	focus: () -> (),
}
export type Box = { get: () -> boolean, set: (isOn: boolean) -> (), setUsable: (isUsable: boolean) -> (), setText: (text: string) -> () }
export type Button = { element: Element, setText: (text: string) -> (), setUsable: (isUsable: boolean) -> (), setPressed: (isPressed: boolean) -> () }

local Form = {}
Form.__index = Form

type Fields = {
	parent: Element,
	controls: { [string]: Control },
	onChange: ((name: string) -> ())?,
}
export type Form = setmetatable<Fields, typeof(Form)>

local function make(parent: Element, class: string, at: Place, height: number): Element
	local element = ui.create("div", parent)
	element:setClass(class, true)
	put(element, at.x, at.y, at.width, at.height or height)
	return element
end

local function told(form: Form, name: string?)
	if form.onChange and name then
		modules.call(form.onChange, name)
	end
end

-- What the player has changed and chosen so far.
function Form.values(self: Form): { [string]: any }
	local values = {}
	for name, control in self.controls do
		values[name] = control.get()
	end
	return values
end

-- As values gave it once. What isn't there any more is left out.
function Form.fill(self: Form, values: { [string]: any })
	for name, value in values do
		local control = self.controls[name]
		if control and type(control.get()) == type(value) then
			control.set(value)
		end
	end
end

function Form.text(self: Form, options: Place & { text: string, class: string? }): Element
	local element = make(self.parent, "corelib-text", options, LINE)
	element:setClass("lines", string.find(options.text, "\n", 1, true) ~= nil) -- one line is in the middle of its height, several begin at its top
	if options.class then
		element:setClass(options.class, true)
	end
	element.text = options.text
	return element
end

function Form.line(self: Form, options: Place)
	make(self.parent, "corelib-line", options, 2)
end

-- One line, or as many as height has room for with isLong.
function Form.field(self: Form, options: Place & { name: string?, text: string?, most: number?, isLong: boolean?, isReadOnly: boolean? }): Field
	local element = ui.load(if options.isLong then "area.rml" else "field.rml", { parent = self.parent })
	put(element, options.x, options.y, options.width, options.height or 20)
	element:setClass("low", options.height == 16)
	if options.most then
		element:setAttribute("maxlength", options.most)
	end
	local text, isUsable = options.text or "", true
	element:setAttribute("value", text)
	-- What stands in one that can't be changed can still be selected and copied.
	local isFixed = options.isReadOnly == true
	if isFixed then
		element:setAttribute("readonly", "")
		element:setClass("fixed", true)
	end
	element:on("change", function(event)
		local now = tostring(event.value)
		if now ~= text then
			text = now
			told(self, options.name)
		end
	end)
	local field: Field = {
		element = element,
		get = function()
			return text
		end,
		set = function(now)
			if now ~= text then
				text = now
				element:setAttribute("value", now)
			end
		end,
		setUsable = function(isIt)
			if isIt ~= isUsable then
				isUsable = isIt
				element:setClass("shut", not isIt)
				element:setAttribute("readonly", if isIt and not isFixed then nil else "")
			end
		end,
		focus = function()
			element:focus()
		end,
	}
	if options.name then
		self.controls[options.name] = field :: any
	end
	return field
end

-- For what no module may know: the player types it, and the client has it. What is typed is in no event and no value.
function Form.secret(self: Form, options: Place & { secret: string }): { element: Element, focus: () -> () }
	local element = ui.create("secret", self.parent)
	element:setClass("corelib-field", true)
	element:setAttribute("name", options.secret)
	put(element, options.x, options.y, options.width, options.height or 20)
	return {
		element = element,
		focus = function()
			element:focus()
		end,
	}
end

-- One line with the chosen text; a click shows all of them below it.
function Form.dropdown(self: Form, options: Place & { name: string, choices: { string }, chosen: number }): { set: (index: number) -> (), get: () -> number }
	local height = options.height or 16
	local element = make(self.parent, "corelib-dropdown", options, height)
	element:setAttribute("id", options.name)
	local text = make(element, "text", { x = 3, y = 1, width = options.width - 18 }, LINE)
	for row = 0, 3 do
		make(element, "arrow", { x = options.width - 11 + row, y = (height - 4) // 2 + row, width = 7 - 2 * row }, 1)
	end
	local now = 0
	local list: Element? = nil
	local function set(index: number)
		now = index
		text.text = options.choices[index] or ""
	end
	local function close()
		if list then
			list:remove()
			list = nil
		end
	end
	element:on("click", function()
		-- Below the list is what takes a click beside it.
		local cover = make(self.parent, "corelib-dropdown-cover", { x = -1000, y = -1000, width = 3000 }, 3000)
		list = cover
		cover:on("click", close)
		local rows = make(cover, "corelib-dropdown-list", { x = options.x + 1000, y = options.y + height - 1 + 1000, width = options.width }, #options.choices * 16 + 2)
		for index, choice in options.choices do
			local row = make(rows, "row", { x = 1, y = (index - 1) * 16 + 1, width = options.width - 2 }, 16)
			row:setClass("chosen", index == now)
			row.text = choice
			row:on("click", function()
				close()
				if index ~= now then
					set(index)
					told(self, options.name)
				end
			end)
		end
	end)
	set(options.chosen)
	local its = {
		get = function()
			return now
		end,
		set = set,
	}
	self.controls[options.name] = its
	return its
end

local function box(form: Form, options: Place & { text: string, tooltip: string? }, isOn: boolean, onPress: () -> ()): Box
	local element = make(form.parent, "corelib-check", options, 22)
	local isUsable = true
	make(element, "box", { x = 6, y = 5, width = 12 }, 12)
	local text = ui.create("div", element)
	text:setClass("text", true)
	text.text = options.text
	element:setAttribute("tooltip", options.tooltip or "")
	element:setClass("on", isOn)
	element:on("click", function()
		if isUsable then
			onPress()
		end
	end)
	return {
		get = function()
			return isOn
		end,
		set = function(isIt)
			if isIt ~= isOn then
				isOn = isIt
				element:setClass("on", isOn)
			end
		end,
		setUsable = function(isIt)
			if isIt ~= isUsable then
				isUsable = isIt
				element:setClass("shut", not isIt)
			end
		end,
		setText = function(now)
			text.text = now
		end,
	}
end

function Form.check(self: Form, options: Place & { name: string, text: string, tooltip: string?, isOn: boolean? }): Box
	local its: Box
	its = box(self, options, options.isOn == true, function()
		its.set(not its.get())
		told(self, options.name)
	end)
	self.controls[options.name] = its
	return its
end

-- Boxes of which one is chosen, each at its own place.
function Form.choice(self: Form, name: string, chosen: number, places: { Place & { text: string, tooltip: string? } }): { Box }
	local boxes: { Box } = {}
	local now = chosen
	local function set(index: number)
		if index ~= now then
			if boxes[now] then
				boxes[now].set(false)
			end
			now = index
			if boxes[now] then
				boxes[now].set(true)
			end
		end
	end
	for index, options in places do
		boxes[index] = box(self, options, index == chosen, function()
			set(index)
			told(self, name)
		end)
	end
	self.controls[name] = {
		get = function()
			return now
		end,
		set = set,
	}
	return boxes
end

-- Buttons with a picture of which one is chosen; skin: "" for none.
function Form.pictures(self: Form, name: string, chosen: number, places: { { x: number, y: number, skin: string } })
	local buttons: { Button } = {}
	local now = chosen
	local function set(index: number)
		if buttons[now] then
			buttons[now].setPressed(false)
		end
		now = index
		if buttons[now] then
			buttons[now].setPressed(true)
		end
	end
	for index, place in places do
		local button = self:button({ x = place.x, y = place.y, class = "icon", id = `{name}-{index}`, onClick = function()
			set(index)
			told(self, name)
		end })
		if place.skin ~= "" then
			local picture = ui.create("div", button.element)
			picture:setClass("picture", true)
			picture:setStyle("decorator", `skin({place.skin})`)
		end
		buttons[index] = button
	end
	set(chosen)
	self.controls[name] = {
		get = function()
			return now
		end,
		set = set,
	}
end

-- skin: of a button of another size; class: "small", "medium" and "large" are those, and "icon" is for a picture that you put into element.
function Form.button(self: Form, options: { x: number, y: number, text: string?, tooltip: string?, class: string?, id: string?, onClick: () -> () }): Button
	local onClick = check.handler(options.onClick, "onClick")
	local element = ui.create("button", self.parent)
	element:setClass("corelib-button", true)
	if options.class then
		element:setClass(options.class, true)
	end
	if options.id then
		element:setAttribute("id", options.id)
	end
	element:setStyle("left", `{options.x}px`)
	element:setStyle("top", `{options.y}px`)
	element:setAttribute("tooltip", options.tooltip or "")
	element.text = options.text or ""
	local isUsable = true
	element:on("click", function()
		if isUsable then
			modules.call(onClick)
		end
	end)
	return {
		element = element,
		setText = function(text)
			element.text = text
		end,
		setUsable = function(isIt)
			isUsable = isIt
			element:setClass("shut", not isIt)
		end,
		setPressed = function(isPressed)
			element:setClass("pressed", isPressed)
		end,
	}
end

-- A bar with the numbers from least to most.
function Form.slider(self: Form, options: Place & { name: string, least: number, most: number, now: number }): Element
	local element = ui.load("slider.rml", { parent = self.parent })
	put(element, options.x, options.y, options.width, options.height or 12)
	local now = options.now
	element:setAttribute("min", options.least)
	element:setAttribute("max", options.most)
	element:setAttribute("value", now)
	element:on("change", function(event)
		local value = tonumber(event.value)
		if value and math.round(value) ~= now then
			now = math.round(value)
			told(self, options.name)
		end
	end)
	self.controls[options.name] = {
		get = function()
			return now
		end,
		set = function(value: number)
			if value ~= now then
				now = value
				element:setAttribute("value", value)
			end
		end,
	}
	return element
end

-- A line that is too long is cut. onPress: the mouse is on the list; onDouble: the player has clicked twice on the chosen one.
function Form.list(self: Form, options: Place & { name: string?, rows: { Row }, selected: number?, onPress: (() -> ())?, onDouble: (() -> ())? }): List
	local onDouble = if options.onDouble then check.handler(options.onDouble, "onDouble") else nil
	local onPress = if options.onPress then check.handler(options.onPress, "onPress") else nil
	local element = make(self.parent, "corelib-list", options, 100)
	element:setAttribute("scroll-step", LINE)
	element:setAttribute("scroll-margin", 4)
	local inside = ui.create("div", element)
	inside:setClass("rows", true)
	-- Only whole lines are seen.
	local height = options.height or 100
	local rest = height - 2 - (height - 6) // LINE * LINE
	make(self.parent, "corelib-list-foot", { x = options.x + 1, y = options.y + height - 1 - rest, width = options.width - 14 }, rest):setStyle("pointer-events", "none")
	local bar: Element? = nil
	local parts: { Element } = {}
	local rows: { Row } = {}
	local now, barClass = 0, ""
	local field: Element? = nil
	local typed = ""
	local ended: ((text: string) -> ())? = nil

	local function endEdit()
		local onEnd = ended
		ended = nil
		if field then
			field:remove()
			field = nil
		end
		if onEnd then
			modules.call(onEnd, typed)
		end
	end

	local function textOf(row: Row): (string, string)
		if type(row) == "table" then
			return row.text, row.class
		end
		return row, ""
	end
	local function select(index: number, isSeen: boolean?)
		now = if rows[index] then index else 0
		local its = bar or ui.create("div", inside)
		if bar == nil then
			its:setClass("bar", true)
			its:setClass("dark", game.has("details")) -- as 10.98's
			its:setStyle("pointer-events", "none")
			bar = its
		end
		put(its, 1, (now - 1) * LINE + 1, math.max(options.width - 16, 0), if now > 0 then LINE else 0)
		local text, class = "", ""
		if now > 0 then
			text, class = textOf(rows[now])
		end
		its.text = text
		if class ~= barClass then
			if barClass ~= "" then
				its:setClass(barClass, false)
			end
			if class ~= "" then
				its:setClass(class, true)
			end
			barClass = class
		end
		if now > 0 and isSeen then
			element:scrollTo((now - 1) * LINE, LINE + 4)
		end
	end
	local function choose(index: number)
		if rows[index] and index ~= now then
			endEdit()
			select(index, true)
			told(self, options.name)
		end
	end
	local function setRows(new: { Row })
		rows = new
		for _, part in parts do
			part:remove()
		end
		parts = {}
		local first = 1
		while first <= #rows do
			local _, class = textOf(rows[first])
			local texts = {}
			for index = first, math.min(first + TOGETHER - 1, #rows) do
				local text, its = textOf(rows[index])
				if its ~= class then
					break
				end
				table.insert(texts, if text == "" then " " else (string.gsub(text, "\n", " ")))
			end
			local part = ui.create("div", inside)
			part:setClass("lines", true)
			if class ~= "" then
				part:setClass(class, true)
			end
			part:setStyle("height", `{#texts * LINE}px`)
			part.text = table.concat(texts, "\n")
			table.insert(parts, part)
			first += #texts
		end
		if bar then
			bar:remove() -- it is in front of the lines
			bar, barClass = nil, ""
		end
		select(now)
	end

	element:on("mousedown", function(event)
		if onPress then
			modules.call(onPress)
		end
		local its = inside:box()
		if its and event.x < its.x + its.width then
			choose((event.y - its.y - 1) // LINE + 1)
		end
	end)
	if onDouble then
		-- Only the click is a press: it comes when the button is let go.
		local isDouble = false
		inside:on("mousedown", function()
			isDouble = false
		end)
		inside:on("doubleclick", function()
			isDouble = true
		end)
		inside:on("click", function()
			if isDouble and now > 0 then
				isDouble = false
				modules.call(onDouble)
			end
		end)
	end
	local list: List = {
		element = element,
		setRows = setRows,
		select = function(index)
			select(index, true)
		end,
		move = function(by)
			choose(math.clamp(now + by, 1, math.max(#rows, 1)))
		end,
		selected = function()
			return now
		end,
		edit = function(most, onEnd)
			endEdit()
			if now == 0 then
				return
			end
			ended = check.handler(onEnd, "onEnd")
			typed = (textOf(rows[now]))
			local its = ui.load("field.rml", { parent = inside })
			put(its, -1, (now - 1) * LINE - 1, options.width - 12, 16)
			its:setAttribute("maxlength", most)
			its:setAttribute("value", typed)
			its:on("change", function(event)
				typed = tostring(event.value)
			end)
			its:focus(true)
			field = its
		end,
		endEdit = endEdit,
	}
	setRows(options.rows)
	select(options.selected or 0, true)
	if options.name then
		self.controls[options.name] = { get = list.selected, set = list.select }
	end
	return list
end

return function(parent: Element, onChange: ((name: string) -> ())?): Form
	return setmetatable({
		parent = parent, controls = {},
		onChange = if onChange then check.handler(onChange, "onChange") else nil,
	}, Form) :: any
end
