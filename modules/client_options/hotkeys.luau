--!strict
-- The hotkeys: a line for each, the text of the chosen one, and from 8.00 on an object in its place and what it is used on. They stand
-- in parent: a page of the options, or the classic client's window.

local corelib = modules.require("corelib")

type Hotkey = { key: string, text: string, isHidden: boolean?, isSent: boolean, object: number, count: number, use: number, hasUse: boolean }

-- By use, from 0 on.
local USES = {
	[0] = { text = "(use object with crosshairs)", class = "client-hotkey-crosshairs" },
	[1] = { text = "(use object on target)", class = "client-hotkey-target" },
	[2] = { text = "(use object on yourself)", class = "client-hotkey-yourself" },
}
local BUTTONS = { { use = 2, y = 226, text = "Use on yourself" }, { use = 1, y = 259, text = "Use on target" }, { use = 0, y = 293, text = "With crosshairs" } }

local function rowOf(its: Hotkey): any
	local text, class = if its.isHidden then "(not shown)" else its.text, if its.isSent then "client-hotkey-sent" else "client-hotkey"
	if its.object ~= 0 then
		local use = if its.hasUse then USES[its.use] else { text = "(use object)", class = "client-hotkey-use" }
		text, class = use.text, use.class
	end
	return { text = `{its.key}: {text}`, class = class }
end

export type Part = { width: number, height: number, onKey: (key: string) -> (), values: () -> any, fill: (kept: any) -> (), focus: () -> () }

-- note: the player has changed something. pick: the object is to be chosen in the game.
return function(parent: Element, values: any, note: () -> (), pick: () -> ()): Part
	local width = if values.hasObjects then 251 else 200
	local hotkeys: { Hotkey } = {}
	for index, its in values.hotkeys do
		hotkeys[index] = table.clone(its)
	end

	local form: any, list: any, field: any, sent: any
	local item: Element? = nil
	local uses: { [number]: any } = {}
	local isSeen = false -- only then its field takes the keyboard

	local function showRows()
		local rows = {}
		for index, its in hotkeys do
			rows[index] = rowOf(its)
		end
		list.setRows(rows)
	end
	local function showChosen()
		local its = hotkeys[list.selected()]
		local isText = its ~= nil and its.object == 0
		field.set(if isText then its.text else "")
		field.setUsable(isText)
		sent.set(isText and its.isSent)
		sent.setUsable(isText and (its.text ~= "" or its.isHidden == true))
		if isText and isSeen then
			field.focus()
		end
		if item then
			item:setAttribute("id", if its then its.object else 0)
			item:setAttribute("count", if its then its.count else 0)
			for use, button in uses do
				local isIt = its ~= nil and its.object ~= 0 and its.hasUse
				button.setUsable(isIt)
				button.setPressed(isIt and its.use == use)
			end
		end
	end
	local function change(how: (its: Hotkey) -> ())
		local its = hotkeys[list.selected()]
		if its then
			how(its)
			showRows()
			showChosen()
			note()
		end
	end

	form = corelib.form(parent, function(name: string)
		if name == "chosen" then
			showChosen()
			note()
		elseif name == "text" then
			change(function(its)
				its.text, its.isHidden = field.get(), nil
				its.isSent = its.isSent and its.text ~= ""
			end)
		elseif name == "isSent" then
			change(function(its)
				its.isSent = sent.get()
			end)
		end
	end)
	form:text({ x = 0, y = 0, width = width, text = "Available hotkeys:" })
	list = form:list({ name = "chosen", x = 0, y = 15, width = width, height = 104, rows = {} })
	form:text({ x = 0, y = 132, width = width, text = "Edit hotkey text:" })
	field = form:field({ name = "text", x = 0, y = 147, width = width, height = 16, most = values.most })
	sent = form:check({ name = "isSent", x = 0, y = 176, width = width, text = "Send automatically" })
	if values.hasObjects then
		form:text({ x = 0, y = 211, width = width, text = "Edit hotkey object:" })
		local frame = ui.create("div", parent)
		frame:setClass("client-hotkey-object", true)
		item = ui.create("item", frame)
		form:button({ x = 66, y = 226, class = "large", id = "pick", text = "Select Object", onClick = function()
			if hotkeys[list.selected()] then
				pick()
			end
		end })
		form:button({ x = 66, y = 259, class = "large", id = "clear", text = "Clear Object", onClick = function()
			change(function(its)
				if its.object ~= 0 then
					its.object, its.count, its.use, its.hasUse = 0, 0, 0, false
					its.text, its.isHidden, its.isSent = "", nil, false
				end
			end)
		end })
		for _, button in BUTTONS do
			uses[button.use] = form:button({ x = 165, y = button.y, class = "large", id = `use-{button.use}`, text = button.text, onClick = function()
				change(function(its)
					its.use = button.use
				end)
			end })
		end
	end
	showRows()
	list.select(values.chosen)
	showChosen()

	return {
		width = width, height = if values.hasObjects then 313 else 198,
		onKey = function(key: string)
			if key == "Up" then
				list.move(-1)
			elseif key == "Down" then
				list.move(1)
			end
		end,
		focus = function()
			isSeen = true
			showChosen()
		end,
		values = function()
			local all = {}
			for index, its in hotkeys do
				all[index] = { text = its.text, isHidden = its.isHidden, isSent = its.isSent, object = its.object, use = its.use }
			end
			return { chosen = list.selected(), hotkeys = all }
		end,
		fill = function(kept: any)
			for index, its in hotkeys do
				local own = kept.hotkeys[index]
				its.text, its.isHidden, its.isSent = own.text, own.isHidden, own.isSent
				if own.object == 0 then
					its.object, its.count, its.hasUse = 0, 0, false
				end
				its.use = own.use
			end
			showRows()
			list.select(kept.chosen)
			showChosen()
		end,
	}
end
