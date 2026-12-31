--!strict
-- The settings of a mod, and its keys: the client's page for what the mod has asked with settings.check and the others. All texts are
-- the mod's, and none can pass for the client's: the title says whose page it is.

local corelib = modules.require("corelib")

type Setting = { name: string, label: string, kind: string, value: any, default: any, least: number?, most: number?, choices: { string }? }
type Key = { id: string, label: string, keys: string, default: string }

local WIDTH, MOST_HEIGHT = 290, 340
local INSIDE = WIDTH - 16 -- beside the scroll bar
local FIELD = 110 -- of a key

return function(question: any): any
	local settings: { Setting }, keys: { Key } = question.values.settings, question.values.keys
	local form: any
	local fill: (kept: { [string]: any }) -> ()
	local texts: { [string]: Element } = {} -- of the sliders and choices, whose value is in the text
	local chosen: { [string]: number } = {} -- of the choices
	local dialog = corelib.dialog({
		title = question.values.title, width = WIDTH,
		buttons = { { id = "reset", text = "Reset" }, { id = "ok", text = "Ok", key = "Return" }, { id = "cancel", text = "Cancel", key = "Escape" } },
		onButton = function(button: string)
			if button ~= "reset" then
				question.answer(button)
				return
			end
			local defaults = {}
			for index, its in settings do
				defaults[`setting {index}`] = its.default
			end
			for index, its in keys do
				defaults[`key {index}`] = its.default
			end
			fill(defaults)
			question.note()
		end,
	})
	local outer = ui.create("div", dialog.content)
	outer:setClass("client-mod-settings", true)
	local inner = ui.create("div", outer)
	inner:setClass("inside", true)

	local function show(name: string)
		local index = tonumber(string.match(name, "^setting (%d+)$"))
		local its = if index then settings[index] else nil
		if its and texts[name] then
			texts[name].text = if its.kind == "slider" then `{its.label}: {form:values()[name]}` else (its.choices :: { string })[chosen[name]]
		end
	end
	form = corelib.form(inner, function(name: string)
		show(name)
		question.note()
	end)

	-- The value of each control by its name: a choice's is its text.
	local function values(): { [string]: any }
		local all = form:values()
		for name, index in chosen do
			all[name] = (settings[tonumber(string.match(name, "%d+")) :: number].choices :: { string })[index]
		end
		return all
	end
	fill = function(kept: { [string]: any })
		form:fill(kept)
		for name in chosen do
			local its = settings[tonumber(string.match(name, "%d+")) :: number]
			chosen[name] = table.find(its.choices :: { string }, kept[name]) or chosen[name]
		end
		for name in texts do
			show(name)
		end
	end

	local y = 0
	for index, its in settings do
		local name = `setting {index}`
		if its.kind == "check" then
			form:check({ name = name, x = 0, y = y, width = INSIDE, text = its.label, isOn = its.value })
			y += 28
		elseif its.kind == "slider" then
			texts[name] = form:text({ x = 0, y = y, width = INSIDE, text = "", class = "client-option-name" })
			form:slider({ name = name, x = 0, y = y + 15, width = INSIDE, least = its.least :: number, most = its.most :: number, now = its.value })
			y += 36
		elseif its.kind == "choice" then
			local choices = its.choices :: { string }
			chosen[name] = table.find(choices, its.value) or 1
			form:text({ x = 0, y = y, width = INSIDE, text = its.label, class = "client-option-name" })
			texts[name] = form:text({ x = 40, y = y + 18, width = INSIDE - 80, text = "", class = "client-option-choice" })
			local function step(by: number)
				chosen[name] = (chosen[name] - 1 + by) % #choices + 1
				show(name)
				question.note()
			end
			form:button({ x = 0, y = y + 15, class = "small", id = `before-{index}`, text = "<", onClick = function()
				step(-1)
			end })
			form:button({ x = INSIDE - 34, y = y + 15, class = "small", id = `after-{index}`, text = ">", onClick = function()
				step(1)
			end })
			y += 44
		else
			form:text({ x = 0, y = y, width = INSIDE, text = its.label, class = "client-option-name" })
			form:field({ name = name, x = 0, y = y + 15, width = INSIDE, height = 16, text = its.value, most = 200 })
			y += 40
		end
	end
	if #keys > 0 then
		if #settings > 0 then
			form:line({ x = 0, y = y, width = INSIDE })
			y += 12
		end
		form:text({ x = 0, y = y, width = INSIDE, text = "Keys, such as Ctrl+U or F5:" })
		y += 20
		for index, its in keys do
			local label = form:text({ x = 0, y = y + 1, width = INSIDE - FIELD - 8, text = its.label, class = "client-option-name" })
			label:setAttribute("tooltip", its.label)
			local field = form:field({ name = `key {index}`, x = INSIDE - FIELD, y = y, width = FIELD, height = 16, text = its.keys, most = 40 })
			field.element:setAttribute("tooltip", `The mod's own: {its.default}`)
			y += 20
		end
	end
	y = math.max(y - 4, 22)
	inner:setStyle("height", `{y}px`)
	outer:setStyle("height", `{math.min(y, MOST_HEIGHT)}px`)
	for name in texts do
		show(name)
	end

	return {
		dialog = dialog,
		values = function(isAnswer: boolean): any
			local all = values()
			if not isAnswer then
				return all
			end
			local ofSettings, ofKeys = {}, {}
			for index, its in settings do
				ofSettings[its.name] = all[`setting {index}`]
			end
			for index, its in keys do
				ofKeys[its.id] = all[`key {index}`]
			end
			return { settings = ofSettings, keys = ofKeys }
		end,
		fill = fill,
	}
end
