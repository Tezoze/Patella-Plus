--!strict
-- What is reported: a gamemaster's rule violation, and from 8.60 on a player's report in four steps. The client keeps the report from
-- step to step.

local corelib = modules.require("corelib")

type Reason = { id: number, text: string, actions: { { id: number, text: string } }, canBanIp: boolean, hasStatement: boolean }

local WIDTH, HEIGHT = 512, 356 -- of the four steps
local FIELD, FIELD_WIDTH, BUTTON = 104, 318, 426

ui.load("reports.rml"):remove() -- its styles stay

-- How much can still be written, or what is missing.
local function hintBelow(form: any, x: number, y: number, width: number, most: number, missing: string?): (text: string) -> ()
	local hint = form:text({ x = x, y = y, width = width, text = "", class = "game-report-hint" })
	return function(text: string)
		local isMissing = missing ~= nil and text == ""
		hint:setClass("missing", isMissing)
		hint.text = if isMissing then missing :: string else `{most - (utf8.len(text) or most)} characters left`
	end
end

-- One of the four steps: its text, a line below it and, from the second on, a way back.
local function openStep(question: any, textHeight: number, last: string?, onKey: ((key: string) -> ())?): (any, any, (handler: () -> ()) -> ())
	local buttons = { { id = "cancel", text = "Cancel", key = "Escape" } }
	if last then
		buttons = { { id = "previous", text = "Previous" } :: any, { id = string.lower(last), text = last }, { id = "cancel", text = "Cancel", key = "Escape" } }
	end
	local dialog = corelib.dialog({ title = question.values.title, width = WIDTH, height = HEIGHT, buttons = buttons, onButton = question.answer, onKey = onKey })
	local changed: () -> () = function() end
	local form = corelib.form(dialog.content, function()
		changed()
		question.note()
	end)
	form:text({ x = 0, y = 0, width = WIDTH, height = textHeight, text = question.values.text })
	form:line({ x = 0, y = textHeight + 3, width = WIDTH })
	return dialog, form, function(handler)
		changed = handler
		handler()
	end
end

local kinds: { [string]: (question: any) -> any } = {
	["rule-violation"] = function(question)
		local values = question.values
		local reasons: { Reason } = values.reasons
		local reasonList: any, actionList: any
		local dialog = corelib.dialog({
			title = values.title, width = 300, height = 346,
			buttons = { { id = "ok", text = "Ok", key = "Return" }, { id = "cancel", text = "Cancel", key = "Escape" } },
			onButton = question.answer,
		})
		local statement: any, bans: any
		local onChange: (name: string) -> ()
		local form = corelib.form(dialog.content, function(name: string)
			onChange(name)
		end)
		local function label(y: number, text: string)
			form:text({ x = 0, y = y, width = 300, text = text })
		end
		label(0, "Name")
		local name = form:field({ name = "name", x = 0, y = 15, width = 300, height = 16, text = values.name, most = values.mostName, isReadOnly = not values.canName })
		label(46, "Statement")
		statement = form:field({ x = 0, y = 61, width = 300, height = 16, text = values.statement, isReadOnly = true })
		label(92, "Reason")
		local rows = {}
		for index, reason in reasons do
			rows[index] = reason.text
		end
		reasonList = form:list({ name = "reason", x = 0, y = 107, width = 300, height = 77, rows = rows })
		label(199, "Action")
		actionList = form:list({ name = "action", x = 0, y = 214, width = 300, height = 49, rows = {} })
		bans = form:check({ name = "bansIp", x = 0, y = 278, width = 300, text = "IP Address Banishment" })
		bans.setUsable(false)
		label(315, "Comment")
		local comment = form:field({ name = "comment", x = 0, y = 330, width = 300, height = 16, most = values.most })

		local function showReason()
			local reason = reasons[reasonList.selected()]
			local actions = {}
			for index, action in if reason then reason.actions else {} do
				actions[index] = action.text
			end
			actionList.select(0)
			actionList.setRows(actions)
			bans.set(false)
			bans.setUsable(reason ~= nil and reason.canBanIp)
			statement.setUsable(reason == nil or reason.hasStatement)
			statement.set(if reason == nil or reason.hasStatement then values.statement else "")
		end
		function onChange(name_: string)
			if name_ == "reason" then
				showReason()
			end
			question.note()
		end
		if values.canName then
			name.focus()
		else
			comment.focus()
		end
		return {
			dialog = dialog,
			values = function()
				local reason = reasons[reasonList.selected()]
				local action = if reason then reason.actions[actionList.selected()] else nil
				return {
					name = name.get(), comment = comment.get(), bansIp = bans.get(),
					reason = if reason then reason.id else nil, action = if action then action.id else nil,
				}
			end,
			fill = function(kept: any)
				name.set(kept.name)
				comment.set(kept.comment)
				for index, reason in reasons do
					if reason.id == kept.reason then
						reasonList.select(index)
						showReason()
						for number, action in reason.actions do
							if action.id == kept.action then
								actionList.select(number)
							end
						end
					end
				end
				bans.set(kept.bansIp)
			end,
		}
	end,

	["report-1"] = function(question)
		local values = question.values
		local dialog, form, onChange = openStep(question, 28)
		local rowHeight = if values.canName then 31 else 16
		local y = 35 + math.max((20 - rowHeight) // 2, 0)
		form:text({ x = 0, y = y - 1, width = FIELD, text = "Character Name:" })
		local name = form:field({ name = "name", x = FIELD, y = y, width = FIELD_WIDTH, height = 16, text = values.name, most = values.most, isReadOnly = not values.canName })
		local function row(at: number, id: string, text: string)
			form:button({ x = BUTTON, y = at, id = id, class = "large", text = text, onClick = function()
				question.answer(id)
			end })
		end
		row(35, "name", "Report Name")
		if values.canName then
			local show = hintBelow(form, FIELD, y + 17, FIELD_WIDTH, values.most, "Please enter a name.")
			onChange(function()
				show(name.get())
			end)
			name.focus()
		end
		y = 35 + 16 + math.max(rowHeight, 20)
		if values.hasStatement then
			form:text({ x = 0, y = y - 1, width = FIELD, text = "Statement:" })
			form:field({ x = FIELD, y = y, width = FIELD_WIDTH, height = 118, isLong = true, isReadOnly = true, text = values.statement })
			row(y, "statement", "Report Statement")
			y += 118 + 16
		end
		if values.hasBot then
			form:text({ x = 0, y = y + 1, width = FIELD, text = "Bot/Macro:" })
			form:field({ x = FIELD, y = y + 2, width = FIELD_WIDTH, height = 16, isReadOnly = true, text = values.name })
			row(y, "bot", "Report Bot/Macro")
		end
		return { dialog = dialog, form = form }
	end,

	["report-2"] = function(question)
		local values = question.values
		local list: any
		local dialog, form, onChange = openStep(question, 28, "Next", function(key: string)
			if key == "Up" or key == "Down" then
				list.move(if key == "Up" then -1 else 1)
			end
		end)
		local rows = {}
		for index, reason in values.reasons do
			rows[index] = reason.text
		end
		list = form:list({ name = "chosen", x = 0, y = 34, width = WIDTH, height = 161, rows = rows, selected = values.chosen })
		local about = form:field({ x = 0, y = 196, width = WIDTH, height = 146, isLong = true, isReadOnly = true })
		local hint = form:text({ x = 0, y = 342, width = WIDTH, text = "", class = "game-report-hint" })
		hint:setClass("missing", true)
		local function show()
			local reason = values.reasons[list.selected()]
			about.set(if reason then reason.about else "")
			hint.text = if reason then "" else "Please select a reason."
		end
		onChange(show)
		return { dialog = dialog, form = form, fill = function(kept: any)
			form:fill(kept)
			show()
		end }
	end,

	["report-3"] = function(question)
		local values = question.values
		local dialog, form, onChange = openStep(question, 28, "Next")
		local fields = 1 + (if values.hasTranslation then 1 else 0) + (if values.isOfStatement then 1 else 0)
		local texts = 2 + (if values.hasTranslation then 2 else 0) + (if values.isOfStatement then 1 else 0)
		local y = 35
		local height = (HEIGHT - texts * 14 - (fields * 4 - 3) * 2 - y) // fields
		local shows: { () -> () } = {}
		local first: any = nil
		local function add(title: string, options: any, missing: string?)
			form:text({ x = 0, y = y - 2, width = WIDTH, text = title })
			options.x, options.y, options.width, options.height, options.isLong = 0, y + 16, WIDTH, height, true
			local field = form:field(options)
			y += 16 + height + 4
			if options.name then
				local show = hintBelow(form, 0, y - 4, WIDTH, values.most, missing)
				table.insert(shows, function()
					show(field.get())
				end)
				first = first or field
				y += 14
			end
		end
		if values.isOfStatement then
			add("Statement:", { text = values.statement, isReadOnly = true })
		end
		if values.hasTranslation then
			add("Please give a translation if you report something that is not in English:", { name = "translation", text = values.translation, most = values.most })
		end
		add("Please give us more details about your report:", { name = "comment", text = values.comment, most = values.most }, "Please enter a comment.")
		local function show()
			for _, each in shows do
				each()
			end
		end
		onChange(show)
		first.focus()
		return { dialog = dialog, form = form, fill = function(kept: any)
			form:fill(kept)
			show()
		end }
	end,

	["report-4"] = function(question)
		local values = question.values
		local dialog, form = openStep(question, 42, "Send")
		local fields = 1 + (if values.hasTranslation then 1 else 0) + (if values.isOfStatement then 1 else 0)
		local y = 49
		local height = (HEIGHT - (fields + 1) * 2 - 14 - 14 - y) // fields
		local function add(title: string, text: string, isLong: boolean)
			local its = if isLong then height else 14
			form:text({ x = 0, y = y - 1, width = FIELD, text = title })
			form:field({ x = FIELD, y = y, width = WIDTH - FIELD, height = its, isLong = isLong, isReadOnly = true, text = text })
			y += its + 2
		end
		add("Name:", values.name, false)
		add("Reason:", values.reason, false)
		if values.isOfStatement then
			add("Statement:", values.statement, true)
		end
		if values.hasTranslation then
			add("Translation:", values.translation, true)
		end
		add("Comment:", values.comment, true)
		return { dialog = dialog, form = form }
	end,
}

local show = corelib.asks(kinds)
for name in kinds do
	dialogs.claim(name, function(asked)
		show(asked)
	end)
end
