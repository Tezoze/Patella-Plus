--!strict
-- The simple dialogs: messages, questions, the ones that wait for something, and those of the help. The client says what is asked and
-- what each answer does; here is only how it looks. One dialog is open at a time.

local corelib = modules.require("corelib")

type View = { dialog: any, form: any?, values: ((isAnswer: boolean) -> any)?, update: ((values: any) -> ())? }
type Question = { values: any, answer: (button: string) -> (), note: () -> () }

ui.load("dialogs.rml"):remove() -- its styles stay: the help bubble needs them before there is a dialog

local OK = { id = "ok", text = "Ok", key = "Return" }
local CANCEL = { id = "cancel", text = "Cancel", key = "Escape" }

-- With one button Escape is that one, too.
local function open(question: Question, buttons: { any }, options: any?): (any, Element)
	local its = options or {}
	local onKey = its.onKey
	local dialog = corelib.dialog({
		title = question.values.title, width = its.width, height = its.height, buttons = buttons,
		onButton = question.answer,
		onKey = function(key: string)
			if key == "Escape" then
				question.answer(buttons[1].id)
			elseif onKey then
				onKey(key)
			end
		end,
	})
	local inside = ui.load("dialogs.rml", { parent = dialog.content })
	inside:setClass("is-text", its.width == nil)
	return dialog, inside
end

-- One line is in the middle of its height, several begin at its top.
local function setMessage(element: Element, text: string)
	element:setClass("lines", string.find(text, "\n", 1, true) ~= nil)
	element.text = text
end

local function openText(question: Question, buttons: { any }, letters: { [string]: string }?): View
	local dialog, inside = open(question, buttons, {
		onKey = function(key: string)
			local id = if letters then letters[string.lower(key)] else nil
			if id then
				question.answer(id)
			end
		end,
	})
	local text = ui.create("div", inside)
	text:setClass("message", true)
	setMessage(text, question.values.text)
	return { dialog = dialog, update = function(now)
		dialog:setTitle(now.title)
		setMessage(text, now.text)
	end }
end

-- Texts, pictures and skins, each where the client has put it.
local function addParts(parent: Element, parts: { any })
	parent:setClass("client-parts", true)
	for _, part in parts do
		local element = ui.create("div", parent)
		element:setClass("part", true)
		element:setStyle("left", `{part.x}px`)
		element:setStyle("top", `{part.y}px`)
		if part.text then
			element:setClass(`font-{part.font}`, true)
			element:setStyle("color", part.color)
			element.text = part.text
		else
			element:setStyle("width", `{part.width}px`)
			element:setStyle("height", `{part.height}px`)
			element:setStyle("decorator", `skin({part.skin})`)
		end
	end
end

local function openParts(question: Question, buttons: { any }): View
	local values = question.values
	local dialog, inside = open(question, buttons, { width = values.width, height = values.height })
	addParts(inside, values.parts)
	return { dialog = dialog }
end

local kinds: { [string]: (question: Question) -> View } = {
	message = function(question)
		return openText(question, { OK })
	end,
	formatted = function(question)
		return openParts(question, { OK })
	end,
	["tutorial-hint"] = function(question)
		return openParts(question, { { id = "cancel", text = "Close" } })
	end,
	question = function(question)
		return openText(question, { { id = "yes", text = "Yes", key = "Return" }, { id = "no", text = "No", key = "Escape" } }, { y = "yes", n = "no" })
	end,
	logout = function(question)
		return openText(
			question,
			{ { id = "exit", text = "Exit" }, { id = "logout", text = "Logout", key = "Return" }, CANCEL },
			{ l = "logout", e = "exit", c = "cancel" }
		)
	end,
	connecting = function(question)
		return openText(question, { { id = "abort", text = "Abort", key = "Return" } })
	end,
	wait = function(question)
		return openText(question, { { id = "abort", text = "Abort", key = "Return" } })
	end,
	death = function(question)
		return openText(question, { OK, CANCEL })
	end,

	reconnect = function(question)
		local values = question.values
		local dialog, inside = open(question, { { id = "abort", text = "Abort", key = "Return" } })
		local function add(class: string, text: string?): Element
			local element = ui.create("div", inside)
			element:setClass(class, true)
			setMessage(element, text or "")
			return element
		end
		add("message", values.text)
		local bar = add("progress")
		local filled = ui.create("div", bar)
		filled:setClass("filled", true)
		local time = add("message", values.time)
		time:setClass("time", true)
		local function update(now: any)
			time.text = now.time
			filled:setStyle("width", `{math.floor(100 * now.now / math.max(now.most, 1))}%`)
		end
		update(values)
		return { dialog = dialog, update = update }
	end,

	-- The number of digits typed is no more than two: the last ones count.
	["move-objects"] = function(question)
		local values = question.values
		local form: any
		local item: Element
		local digit = 0
		local function set(amount: number)
			form:fill({ amount = math.clamp(amount, 1, values.most) })
			item:setAttribute("count", form:values().amount)
			question.note()
		end
		local steps: { [string]: number } = { PageUp = 10, PageDown = -10, Up = 1, Down = -1, Left = -1, Right = 1, Home = 100, End = -100 }
		local dialog, inside = open(question, { OK, CANCEL }, { width = 200, height = 44, onKey = function(key: string)
			local typed = if #key == 1 then tonumber(key) else nil
			if typed then
				set(digit * 10 + typed)
				digit = typed
			elseif steps[key] then
				set(form:values().amount + steps[key])
			end
		end })
		form = corelib.form(inside, function()
			item:setAttribute("count", form:values().amount)
			question.note()
		end)
		item = ui.create("item", inside)
		item:setClass("moved", true)
		item:setAttribute("id", values.item)
		item:setAttribute("count", values.most)
		form:text({ x = 45, y = 2, width = 155, height = 28, text = values.text })
		form:slider({ name = "amount", x = 45, y = 32, width = 155, least = 1, most = values.most, now = values.most })
		return { dialog = dialog, form = form }
	end,

	info = function(question)
		local values = question.values
		local dialog, inside = open(question, { OK }, { width = 208, height = 129 })
		local frame = ui.create("div", inside)
		frame:setClass("frame", true)
		local form = corelib.form(frame)
		form:text({ x = 9, y = 9, width = 190, height = 70, text = values.text, class = "version" })
		form:line({ x = 9, y = 83, width = 190 })
		form:text({ x = 9, y = 103, width = 104, text = values.website })
		form:button({ x = 113, y = 100, text = values.button, class = "large", id = "website", onClick = function()
			question.answer("website")
		end })
		return { dialog = dialog }
	end,

	help = function(question)
		local values = question.values
		local dialog, inside = open(question, { OK }, { width = values.width, height = 185 })
		local form = corelib.form(inside)
		for index, entry in values.entries do
			local y = (index - 1) * 33
			form:button({ x = 0, y = y, text = entry.button, class = "large", id = entry.id, onClick = function()
				question.answer(entry.id)
			end })
			form:text({ x = 99, y = y, width = values.width - 99, height = 28, text = entry.text })
		end
		return { dialog = dialog }
	end,

	-- Of the server, with its own buttons and perhaps a list to choose from. Long names need wider buttons than a dialog has.
	["server-dialog"] = function(question)
		local values = question.values
		local WIDTH = 320
		local pressed = 0
		local list: any
		local isWide = false
		for _, its in values.buttons do
			isWide = isWide or #its.text > 7
		end
		local function press(id: number)
			pressed = id
			question.answer("answer")
		end
		local small: { any } = {}
		for index, its in if isWide then {} else values.buttons do
			small[index] = { id = tostring(its.id), text = its.text }
		end
		local dialog = corelib.dialog({
			title = values.title, width = math.max(WIDTH, if isWide then #values.buttons * 92 else 0), buttons = small,
			onButton = function(id: string)
				press(tonumber(id) :: number)
			end,
			onKey = function(key: string)
				if key == "Return" then
					press(values.enter)
				elseif key == "Escape" then
					press(values.escape)
				elseif list and (key == "Up" or key == "Down") then
					list.move(if key == "Up" then -1 else 1)
				end
			end,
		})
		local inside = ui.load("dialogs.rml", { parent = dialog.content })
		inside:setClass("is-text", true)
		local text = ui.create("div", inside)
		text:setClass("message", true)
		setMessage(text, values.text)
		if #values.choices > 0 then
			local place = ui.create("div", inside)
			place:setClass("choices", true)
			local height = math.min(#values.choices, 10) * 14 + 6
			place:setStyle("height", `{height}px`)
			local rows = {}
			for index, its in values.choices do
				rows[index] = its.text
			end
			list = corelib.form(place, question.note):list({ name = "choice", x = 0, y = 0, width = WIDTH, height = height, rows = rows, selected = 1, onDouble = function()
				press(values.enter)
			end })
		end
		if isWide then
			local place = ui.create("div", inside)
			place:setClass("wide-buttons", true)
			local form = corelib.form(place)
			for index, its in values.buttons do
				form:button({ x = (index - 1) * 92, y = 0, class = "large", id = `button-{its.id}`, text = its.text, onClick = function()
					press(its.id)
				end })
			end
			place:setStyle("width", `{#values.buttons * 92 - 6}px`)
		end
		return {
			dialog = dialog,
			values = function(): any
				local choice = if list then values.choices[list.selected()] else nil
				return { button = pressed, choice = if choice then choice.id else 0 }
			end,
		}
	end,

	hints = function(question)
		local values = question.values
		local list: any
		local steps: { [string]: number } = { Up = -1, Down = 1, PageUp = -6, PageDown = 6, Home = -1000, End = 1000 }
		local dialog, inside = open(question, { OK, CANCEL }, { width = 200, height = values.height, onKey = function(key: string)
			if steps[key] then
				list.move(steps[key])
			end
		end })
		local form = corelib.form(inside, function(_name: string)
			question.note()
		end)
		form:text({ x = 0, y = 0, width = 200, text = values.text })
		list = form:list({ name = "hint", x = 0, y = 15, width = 200, height = values.height - 15, rows = values.hints, selected = values.selected, onDouble = function()
			question.answer("ok")
		end })
		return { dialog = dialog, form = form }
	end,
}

local show = corelib.asks(kinds)
for name in kinds do
	dialogs.claim(name, function(asked)
		show(asked)
	end)
end

return {
	-- For the help bubble, which has the same texts.
	addParts = addParts,
}
