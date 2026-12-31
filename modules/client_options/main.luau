--!strict
-- The options. The client gives a list of them, each with what kind it is: a new one stands here without a change, and one that the
-- builder of the client has fixed isn't in it.

local corelib = modules.require("corelib")
local hotkeys = require("hotkeys")
local modSettings = require("mod_settings")

type Option = {
	id: string, kind: string, text: string, tooltip: string, isUsable: boolean,
	now: any, least: number?, most: number?, unit: string?, choices: { { text: string, tooltip: string?, isUsable: boolean? } }?,
}
type Question = { values: any, answer: (button: string) -> (), note: () -> () }

local ROW = 22 -- a box's height
local OK, CANCEL, HELP = { id = "ok", text = "Ok", key = "Return" }, { id = "cancel", text = "Cancel", key = "Escape" }, { id = "help", text = "Help" }

ui.load("options.rml"):remove() -- its styles stay

local function textOf(option: Option, now: number): string
	if option.unit == "percent" then
		return `{option.text}{now * 100 // (option.most :: number)} %`
	end
	return option.text .. if option.unit == "none at most" and now == option.most then "max" else tostring(now)
end

-- Boxes below each other, and above and below them bars with their texts. Where the client has a choice it is a row of buttons, and a
-- press is for the client at once.
local function openList(question: Question, width: number, pitch: number): any
	local options: { Option } = question.values.options
	local rate: string? = question.values.rate
	local sliders = 0
	for _, option in options do
		if string.len(option.text) > 30 and option.kind == "switch" and width < 230 then
			width = 230
		end
	end
	local dialog = corelib.dialog({ title = question.values.title, width = width, buttons = { HELP, OK, CANCEL }, onButton = question.answer })
	local texts: { [string]: Element } = {}
	local buttons: { any } = {}
	local byId: { [string]: Option } = {}
	local form: any
	form = corelib.form(dialog.content, function(id: string)
		if texts[id] then
			texts[id].text = textOf(byId[id], form:values()[id])
		end
		question.note()
	end)

	local y, last = 0, ""
	for _, option in options do
		byId[option.id] = option
		if option.kind == "switch" then
			form:check({ name = option.id, x = 0, y = y, width = width, text = option.text, tooltip = option.tooltip, isOn = option.now }).setUsable(option.isUsable)
			y += pitch
		elseif option.kind == "slider" then
			y += if last ~= "switch" then 0 elseif sliders > 0 then 3 else 10
			sliders += 1
			texts[option.id] = form:text({ x = 0, y = y, width = width, text = textOf(option, option.now) })
			form:slider({ name = option.id, x = 0, y = y + 15, width = width, least = option.least :: number, most = option.most :: number, now = option.now })
			y += if last == "switch" then 33 else 40
		else
			texts[option.id] = form:text({ x = 0, y = 0, width = width, height = 14, text = option.text, class = "client-option-name" })
			for index, choice in option.choices or {} do
				buttons[index] = form:button({ x = (index - 1) * 70, y = 15, class = "medium", id = `{option.id}-{index}`, text = choice.text, tooltip = choice.tooltip, onClick = function()
					question.answer(`{option.id}-{index}`)
				end })
			end
			y += 51
		end
		last = option.kind
	end
	local rateText = if rate then form:text({ x = 0, y = y, width = width, text = rate }) else nil
	dialog.content:setStyle("height", `{math.max(if rate then y + (if sliders > 1 then 10 else 14) else y - pitch + ROW, ROW)}px`)

	-- What the client changes by itself: the device, and how many pictures there are.
	local function update(now: any)
		if rateText then
			rateText.text = now.rate
		end
		for _, option: Option in now.options do
			if option.kind == "choice" then
				texts[option.id].text = option.text
				texts[option.id]:setAttribute("tooltip", option.text)
				for index, choice in option.choices or {} do
					buttons[index].setPressed(index == option.now)
					buttons[index].setUsable(choice.isUsable ~= false)
				end
			end
		end
	end
	update(question.values)
	return { dialog = dialog, form = form, update = update }
end

local kinds: { [string]: (question: Question) -> any } = {
	options = function(question)
		local pages = question.values.pages
		local dialog = corelib.dialog({
			title = question.values.title, width = 250, buttons = { OK }, onButton = question.answer,
			onKey = function(key: string)
				if key == "Escape" then
					question.answer("ok")
				end
			end,
		})
		local form = corelib.form(dialog.content)
		local y = 0
		for _, page in pages do
			if page.isApart then
				form:line({ x = 0, y = y, width = 250 })
				y += 17
			end
			form:button({ x = 0, y = y, class = "large", id = page.id, text = page.button, onClick = function()
				question.answer(page.id)
			end })
			form:text({ x = 99, y = y, width = 151, height = 28, text = page.text })
			y += 33
		end
		dialog.content:setStyle("height", `{y - 13}px`)
		return { dialog = dialog }
	end,

	["options-general"] = function(question)
		return openList(question, 200, 33)
	end,
	["options-console"] = function(question)
		return openList(question, 260, 35)
	end,
	["options-network"] = function(question)
		return openList(question, 200, 35)
	end,
	["options-graphics-advanced"] = function(question)
		return openList(question, 200, 35)
	end,

	["options-graphics"] = function(question)
		local fullscreen: Option, mode: Option = question.values.options[1], question.values.options[2]
		local list: any
		local dialog = corelib.dialog({
			title = question.values.title, width = 200, height = 185, buttons = { HELP, OK, CANCEL }, onButton = question.answer,
			onKey = function(key: string)
				if key == "Up" then
					list.move(-1)
				elseif key == "Down" then
					list.move(1)
				end
			end,
		})
		local form = corelib.form(dialog.content, question.note)
		form:check({ name = fullscreen.id, x = 0, y = 0, width = 200, text = fullscreen.text, isOn = fullscreen.now })
		form:text({ x = 0, y = 35, width = 200, text = mode.text })
		local rows = {}
		for index, choice in mode.choices or {} do
			rows[index] = choice.text
		end
		list = form:list({ name = mode.id, x = 0, y = 50, width = 200, height = 104, rows = rows, selected = mode.now })
		form:text({ x = 0, y = 171, width = 114, text = "Advanced settings" })
		form:button({ x = 114, y = 167, class = "large", id = "advanced", text = "Advanced", onClick = function()
			question.answer("advanced")
		end })
		return { dialog = dialog, form = form }
	end,

	-- A line for each, and below them what is known of the chosen one.
	["options-skins"] = function(question)
		local skins: { { name: string, about: string, problem: string } } = question.values.skins
		local list: any
		local dialog = corelib.dialog({
			title = question.values.title, width = 260, buttons = { OK, CANCEL }, onButton = question.answer,
			onKey = function(key: string)
				if key == "Up" then
					list.move(-1)
				elseif key == "Down" then
					list.move(1)
				end
			end,
		})
		local about: Element
		local function show()
			local its = skins[list.selected()]
			local isBad = its ~= nil and its.problem ~= ""
			local text = if its == nil then "" elseif isBad then its.problem else its.about
			about.text = text
			about:setAttribute("tooltip", text)
			about:setClass("wrong", isBad)
		end
		local form = corelib.form(dialog.content, function()
			show()
			question.note()
		end)
		local rows = {}
		for index, its in skins do
			rows[index] = { text = its.name, class = if its.problem == "" then "client-skin" else "client-skin-wrong" }
		end
		list = form:list({ name = "skin", x = 0, y = 0, width = 260, height = 104, rows = rows, selected = question.values.chosen })
		about = form:text({ x = 0, y = 112, width = 260, height = 42, text = "\n", class = "client-skin-about" })
		form:text({ x = 0, y = 160, width = 260, text = "Skins are folders in:" })
		local folder = form:text({ x = 0, y = 174, width = 260, text = question.values.folder, class = "client-option-name" })
		folder:setAttribute("tooltip", question.values.folder)
		dialog.content:setStyle("height", "188px")
		show()
		return { dialog = dialog, form = form, fill = function(kept: any)
			form:fill(kept)
			show()
		end }
	end,

	hotkeys = hotkeys,
	["mod-settings"] = modSettings,
}

local show = corelib.asks(kinds)
for name in kinds do
	dialogs.claim(name, function(asked)
		show(asked)
	end)
end
