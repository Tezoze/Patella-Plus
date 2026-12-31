--!strict
-- The window with all options: its pages in a list at the left, the chosen one at the right. The client says which pages there are and what
-- is on each. What the player changes on any of them is kept until Ok or Apply, and the answer has the values of all.

local corelib = modules.require("corelib")
local hotkeys = require("hotkeys")
local skins = require("skins")

type Choice = { text: string, tooltip: string?, isUsable: boolean? }
type Option = {
	id: string, kind: string, text: string, tooltip: string, isUsable: boolean,
	now: any, default: any, least: number?, most: number?, unit: string?, choices: { Choice }?,
}
type Page = { id: string, text: string, kind: string, options: { Option }?, rate: string? }
type Shown = { -- a page
	its: Page, root: Element,
	values: () -> { [string]: any }, fill: (kept: any) -> (),
	onKey: ((key: string) -> ())?, focus: (() -> ())?, reset: (() -> ())?, update: ((now: Page, isApplied: boolean) -> ())?,
	find: ((option: string) -> Element?)?, -- a frame round it
}
type Found = { page: number, option: string?, text: string }
type Question = { values: any, answer: (button: string) -> (), note: () -> () }

local WIDTH, HEIGHT = 480, 330
local LEFT = 124 -- the list
local X, INSIDE = 140, 324 -- a page, and the part of it beside its scroll bar
local PITCH = 25

local function textOf(option: Option, now: number): string
	if option.unit == "percent" then
		return `{option.text}{now * 100 // (option.most :: number)} %`
	end
	return option.text .. if option.unit == "none at most" and now == option.most then "max" else tostring(now)
end

-- The switches below each other, or side by side where there is much else on the page.
local function optionsPage(page: Page, root: Element, note: () -> ()): Shown
	local options = page.options :: { Option }
	local byId: { [string]: Option } = {}
	local known: { [string]: any }, names: { [string]: string } = {}, {} -- what the client has said last
	local texts: { [string]: Element } = {}
	local buttons: { [string]: { any } } = {}
	local pressed: { [string]: number } = {} -- of the rows of buttons
	local form: any
	local switches, others = 0, 0
	for _, option in options do
		byId[option.id], known[option.id], names[option.id] = option, option.now, option.text
		if option.kind == "switch" then
			switches += 1
		else
			others += 1
		end
	end
	local hasColumns = others > 0 and switches > 1
	local function press(id: string, index: number)
		pressed[id] = index
		for number, button in buttons[id] do
			button.setPressed(number == index)
		end
	end
	local inside = ui.create("div", root) -- as high as all of it: the page scrolls
	inside:setClass("inside", true)
	form = corelib.form(inside, function(id: string)
		if texts[id] then
			texts[id].text = textOf(byId[id], form:values()[id])
		end
		note()
	end)

	local places: { [string]: { x: number, y: number, width: number, height: number } } = {}
	local y, column = 0, 0
	for _, option in options do
		if option.kind ~= "switch" and column > 0 then
			y, column = y + PITCH, 0
		end
		if option.kind == "switch" then
			local width = if hasColumns then INSIDE // 2 - 2 else INSIDE
			places[option.id] = { x = column * (INSIDE // 2 + 2), y = y, width = width, height = 22 }
			form:check({ name = option.id, x = column * (INSIDE // 2 + 2), y = y, width = width, text = option.text, tooltip = option.tooltip, isOn = option.now }).setUsable(option.isUsable)
			column += 1
			if not hasColumns or column == 2 then
				y, column = y + PITCH, 0
			end
		elseif option.kind == "slider" then
			places[option.id] = { x = 0, y = y - 2, width = INSIDE, height = 32 }
			texts[option.id] = form:text({ x = 0, y = y, width = INSIDE, text = textOf(option, option.now) })
			form:slider({ name = option.id, x = 0, y = y + 15, width = INSIDE, least = option.least :: number, most = option.most :: number, now = option.now })
			y += 35
		else
			local name = form:text({ x = 0, y = y, width = INSIDE, height = 14, text = option.text, class = "client-option-name" })
			local choices = option.choices or {}
			places[option.id] = { x = 0, y = y - 2, width = INSIDE, height = 38 }
			if #choices > 4 or option.id == "mode" then
				local names = {}
				for index, choice in choices do
					names[index] = choice.text
				end
				form:dropdown({ name = option.id, x = 0, y = y + 15, width = INSIDE, choices = names, chosen = option.now })
				y += 39
			else
				texts[option.id .. " name"] = name
				buttons[option.id] = {}
				for index, choice in choices do
					buttons[option.id][index] = form:button({ x = (index - 1) * 70, y = y + 15, class = "medium", id = `{option.id}-{index}`, text = choice.text, tooltip = choice.tooltip, onClick = function()
						press(option.id, index)
						note()
					end })
					buttons[option.id][index].setUsable(choice.isUsable ~= false)
				end
				press(option.id, option.now)
				y += 44
			end
		end
	end
	if column > 0 then
		y += PITCH
	end
	local rate = if page.rate then form:text({ x = 0, y = y + 2, width = INSIDE, text = page.rate }) else nil
	inside:setStyle("height", `{if rate then y + 16 else y}px`)

	local function show()
		for id, text in texts do
			local option = byId[id]
			if option then
				text.text = textOf(option, form:values()[id])
			end
		end
	end
	local function values()
		local all = form:values()
		for id, index in pressed do
			all[id] = index
		end
		return all
	end
	local function fill(kept: any)
		form:fill(kept)
		for id in pressed do
			if type(kept[id]) == "number" and buttons[id][kept[id]] then
				press(id, kept[id])
			end
		end
		show()
	end
	local hasDefault = false
	for _, option in options do
		hasDefault = hasDefault or option.default ~= nil
	end
	return {
		its = page, root = root, values = values, fill = fill,
		reset = if hasDefault then function()
			local all = {}
			for _, option in options do
				if option.isUsable then
					all[option.id] = option.default
				end
			end
			fill(all)
			note()
		end else nil,
		find = function(id: string)
			local place = places[id]
			if place == nil then
				return nil
			end
			local frame = ui.create("div", inside)
			frame:setClass("client-option-found", true)
			for name, value in place do
				frame:setStyle(if name == "x" then "left" elseif name == "y" then "top" else name, `{value}px`)
			end
			root:scrollTo(place.y, place.height)
			return frame
		end,
		-- What the client changes by itself: the device, how many pictures there are, and the whole screen. What the player has changed
		-- since stays. isApplied: what is pressed was tried, and may have failed.
		update = function(now: Page, isApplied: boolean)
			if rate and now.rate then
				rate.text = now.rate
			end
			for _, option in now.options or {} do
				local row = buttons[option.id]
				if row then
					local name = texts[option.id .. " name"]
					local isOther = isApplied or option.now ~= known[option.id] or option.text ~= names[option.id]
					name.text, names[option.id] = option.text, option.text
					for index, choice in option.choices or {} do
						if row[index] then
							row[index].setUsable(choice.isUsable ~= false)
						end
					end
					if isOther then
						press(option.id, option.now)
					end
				elseif option.now ~= known[option.id] and byId[option.id] then
					form:fill({ [option.id] = option.now })
				end
				known[option.id] = option.now
			end
		end,
	}
end

local function modsPage(page: Page, root: Element, open: () -> ()): Shown
	local form = corelib.form(root)
	form:text({ x = 0, y = 0, width = INSIDE, height = 42, text = "Mods are small programs that add to the game. You turn\nthem on and off in a window of their own." })
	form:button({ x = 0, y = 44, class = "large", id = "mods", text = "Open Mods", onClick = open })
	return {
		its = page, root = root,
		values = function()
			return {}
		end,
		fill = function() end,
	}
end

return function(question: Question): any
	local pages: { Page } = question.values.pages
	local shown: { Shown } = {}
	local now = 0
	local found: { Found } = {} -- what stands in the list while something is searched
	local searched = ""
	local applied = question.values.applied
	local mark: Element? = nil -- round the option that was searched
	local list: any, search: any, reset: any

	local function show(number: number)
		local its = shown[number]
		if its == nil then
			return
		end
		for index, other in shown do
			other.root:setStyle("display", if index == number then "block" else "none")
		end
		now = number
		reset.element:setStyle("display", if its.reset then "block" else "none")
		if its.focus and searched == "" then
			its.focus()
		end
	end
	local function unmark()
		if mark then
			mark:remove()
			mark = nil
		end
	end
	local function showList()
		local rows: { string } = {}
		found = {}
		if searched == "" then
			for index, page in pages do
				rows[index] = page.text
			end
			list.setRows(rows)
			list.select(now)
			return
		end
		local function isIn(text: string?): boolean
			return text ~= nil and string.find(string.lower(text), searched, 1, true) ~= nil
		end
		for index, page in pages do
			if isIn(page.text) then
				table.insert(found, { page = index, text = page.text })
			end
			for _, option in page.options or {} do
				if isIn(option.text) or isIn(option.tooltip) then
					table.insert(found, { page = index, option = option.id, text = option.text })
				end
			end
		end
		for index, its in found do
			rows[index] = its.text
		end
		if #found == 0 then
			rows[1] = "(nothing found)"
		end
		list.setRows(rows)
		list.select(0)
	end
	local function clear()
		searched = ""
		search.set("")
		unmark()
		showList()
		show(now)
	end
	local function go(row: number)
		unmark()
		if searched == "" then
			show(row)
		elseif found[row] then
			show(found[row].page)
			local its = shown[now]
			if its and its.find and found[row].option then
				mark = its.find(found[row].option :: string)
			end
		end
		question.note()
	end

	local dialog = corelib.dialog({
		title = question.values.title, width = WIDTH, height = HEIGHT,
		buttons = {
			{ id = "motd", text = "Motd" }, { id = "help", text = "Help" },
			{ id = "ok", text = "Ok" }, { id = "cancel", text = "Cancel" }, { id = "apply", text = "Apply" },
		},
		onButton = question.answer,
		onKey = function(key: string)
			local its = shown[now]
			if key == "Escape" then
				if searched ~= "" then
					clear()
				else
					question.answer("cancel")
				end
			elseif key == "Return" then
				if searched == "" then
					question.answer("ok")
				elseif found[1] then
					list.select(math.max(list.selected(), 1))
					go(list.selected())
				end
			elseif searched == "" and its and its.onKey then
				its.onKey(key)
			elseif key == "Up" then
				list.move(-1)
			elseif key == "Down" then
				list.move(1)
			end
		end,
	})
	-- These two do nothing to the options: they stand apart, at the left.
	dialog.buttons.motd:setStyle("right", `{WIDTH - 20}px`)
	dialog.buttons.help:setStyle("right", `{WIDTH - 73}px`)

	local own = corelib.form(dialog.content, function(name: string)
		if name == "search" then
			searched = string.lower(string.match(search.get(), "^%s*(.-)%s*$") or "")
			unmark()
			showList()
		elseif name == "pages" then
			go(list.selected())
		end
	end)
	search = own:field({ name = "search", x = 0, y = 0, width = LEFT, height = 16, most = 40 })
	search.element:setAttribute("tooltip", "Search all options")
	list = own:list({ name = "pages", x = 0, y = 22, width = LEFT, height = HEIGHT - 22, rows = {} })
	reset = own:button({ x = X, y = HEIGHT - 20, class = "large", id = "reset", text = "Reset Page", tooltip = "Fills in what these options are at first; nothing changes before Ok or Apply", onClick = function()
		local its = shown[now]
		if its and its.reset then
			its.reset()
		end
	end })

	for index, page in pages do
		local root = ui.create("div", dialog.content)
		root:setClass("client-options-page", true)
		root:setAttribute("id", `page-{page.id}`)
		root:setStyle("left", `{X}px`)
		root:setStyle("width", `{WIDTH - X}px`)
		local its: Shown
		if page.kind == "hotkeys" then
			local part = hotkeys(root, page, question.note, function()
				question.answer("pick")
			end)
			its = { its = page, root = root, values = part.values, fill = part.fill, onKey = part.onKey, focus = part.focus }
		elseif page.kind == "skins" then
			local part = skins(root, page, INSIDE, question.note, function()
				question.answer("make-skin")
			end)
			its = { its = page, root = root, values = part.values, fill = part.fill, onKey = part.onKey }
		elseif page.kind == "mods" then
			its = modsPage(page, root, function()
				question.answer("mods")
			end)
		else
			its = optionsPage(page, root, question.note)
		end
		root:setStyle("height", `{if its.reset then HEIGHT - 28 else HEIGHT}px`)
		shown[index] = its
	end

	local function pageOf(id: string): number
		for index, page in pages do
			if page.id == id then
				return index
			end
		end
		return 1
	end
	show(pageOf(question.values.page))
	showList()

	return {
		dialog = dialog,
		values = function()
			local all: { [string]: any } = { page = if pages[now] then pages[now].id else "" }
			for _, its in shown do
				for name, value in its.values() do
					all[name] = value
				end
			end
			return all
		end,
		fill = function(kept: any)
			for _, its in shown do
				pcall(its.fill, kept) -- another version of the module may have kept something else
			end
			show(pageOf(kept.page))
			showList()
		end,
		update = function(values: any)
			local isApplied = values.applied ~= applied
			applied = values.applied
			for index, page in values.pages do
				local its = shown[index]
				if its and its.update and its.its.id == page.id then
					its.update(page, isApplied)
				end
			end
		end,
	}
end
