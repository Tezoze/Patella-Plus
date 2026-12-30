--!strict
-- The dialogs with fields: letters, lists of names, channels, the VIPs, marks on the map and reports. The client says what is in them
-- and what is wrong with an answer.

local corelib = modules.require("corelib")

type View = { dialog: any, form: any?, values: ((isAnswer: boolean) -> any)?, fill: ((kept: any) -> ())? }
type Question = { values: any, answer: (button: string) -> (), note: () -> () }
type Name = { name: string, isForever: boolean }

ui.load("texts.rml"):remove() -- its styles stay

-- isReturn: Return is the first button's, too.
local function open(question: Question, width: number, height: number, button: string?, isReturn: boolean?, onKey: ((key: string) -> ())?): (any, any)
	local dialog = corelib.dialog({
		title = question.values.title, width = width, height = height,
		buttons = {
			{ id = "ok", text = button or "Ok", key = if isReturn == false then nil else "Return" },
			{ id = "cancel", text = "Cancel", key = "Escape" },
		},
		onButton = question.answer, onKey = onKey,
	})
	return dialog, corelib.form(dialog.content, function()
		question.note()
	end)
end

-- One name.
local function openName(question: Question, width: number, text: string): View
	local dialog, form = open(question, width, 31, "Add")
	form:text({ x = 0, y = 0, width = width, text = text })
	form:field({ name = "name", x = 0, y = 15, width = width, height = 16, most = question.values.most }).focus()
	return { dialog = dialog, form = form }
end

local function byName(question: Question): View
	return openName(question, 225, "Please enter a character name:")
end

-- What the client gives can't be changed.
local function copy(names: { Name }): { Name }
	local own = {}
	for index, name in names do
		own[index] = { name = name.name, isForever = name.isForever }
	end
	return own
end

-- A list of names that are kept, with a box for how long.
local function names(form: any, x: number, its: { Name }, most: number, forever: string, onUse: () -> (), onChange: () -> ())
	its = copy(its)
	local list: any, box: any
	local function rows(): { any }
		local all = {}
		for index, name in its do
			all[index] = if name.isForever then { text = name.name, class = "client-text-forever" } else name.name
		end
		return all
	end
	local function show(index: number)
		list.setRows(rows())
		list.select(index)
		if its[index] then
			box.set(its[index].isForever)
		end
	end
	local function edit()
		local index = list.selected()
		if its[index] then
			list.edit(most, function(text: string)
				its[index].name = text
				list.setRows(rows())
				onChange()
			end)
		end
	end
	local parts = {
		get = function(): { Name }
			return its
		end,
		set = function(new: { Name })
			its = copy(new)
			show(if #new > 0 then 1 else 0)
		end,
		endEdit = function()
			list.endEdit()
		end,
		move = function(by: number)
			list.endEdit()
			list.move(by)
		end,
	}
	list = form:list({ name = `list-{x}`, x = x, y = 50, width = 242, height = 104, rows = rows(), selected = if #its > 0 then 1 else 0, onDouble = edit, onPress = onUse })
	box = form:check({ name = `forever-{x}`, x = x, y = 158, width = 146, text = forever, isOn = #its > 0 and its[1].isForever })
	form:button({ x = x + 161, y = 159, text = "Add", class = "small", id = `add-{x}`, onClick = function()
		onUse()
		list.endEdit()
		table.insert(its, { name = "new entry", isForever = false })
		show(#its)
		edit()
		onChange()
	end })
	form:button({ x = x + 208, y = 159, text = "Delete", class = "small", id = `delete-{x}`, onClick = function()
		list.endEdit()
		local index = list.selected()
		if its[index] then
			table.remove(its, index)
			show(0)
			onChange()
		end
	end })
	return parts, function(name: string)
		local chosen = its[list.selected()]
		if chosen and name == `list-{x}` then
			box.set(chosen.isForever)
		elseif chosen and name == `forever-{x}` and chosen.isForever ~= box.get() then
			list.endEdit()
			chosen.isForever = box.get()
			show(list.selected())
			onChange()
		end
	end
end

local kinds: { [string]: (question: Question) -> View } = {
	text = function(question)
		local values = question.values
		local extra = values.extra
		local dialog: any, form: any
		if values.canWrite then
			dialog, form = open(question, 250, 177 + extra, "Ok", false)
		else
			dialog = corelib.dialog({
				title = values.title, width = 250, height = 177 + extra,
				buttons = { { id = "ok", text = "Ok" } },
				onButton = question.answer,
				onKey = function(key: string)
					if key == "Escape" then
						question.answer("cancel")
					end
				end,
			})
			form = corelib.form(dialog.content)
		end
		local item = ui.create("item", dialog.content)
		item:setClass("client-text-item", true)
		item:setAttribute("id", values.item)
		form:text({ x = 45, y = 0, width = 205, height = 42 + extra, text = values.description })
		local field = form:field({ name = "text", x = 0, y = 45 + extra, width = 250, height = 132, isLong = true, text = values.text, most = values.most, isReadOnly = not values.canWrite })
		if values.canWrite then
			field.focus()
		end
		return { dialog = dialog, form = form }
	end,

	["edit-list"] = function(question)
		local values = question.values
		local dialog, form = open(question, 250, 177, "Ok", false)
		ui.create("div", dialog.content):setClass("client-text-list", true)
		form:text({ x = 45, y = 0, width = 205, height = 28, text = "Enter one name per line." })
		form:field({ name = "text", x = 0, y = 45, width = 250, height = 132, isLong = true, text = values.text, most = values.most }).focus()
		return { dialog = dialog, form = form }
	end,

	["bug-report"] = function(question)
		local dialog, form = open(question, 250, 161, "Send", false)
		form:text({ x = 0, y = 0, width = 250, height = 28, text = "Please use this dialog only to report bugs.\nDo not report rule violations here!" })
		form:field({ name = "text", x = 0, y = 29, width = 250, height = 132, isLong = true, most = question.values.most }).focus()
		return { dialog = dialog, form = form }
	end,

	request = function(question)
		local dialog, form = open(question, 250, 87)
		form:text({
			x = 0, y = 0, width = 250, height = 70,
			text = "Please state the rule violation in one\nclear sentence and wait for a reply\nfrom a gamemaster.\nPlease note that your message will\ndisappear if you close this channel.",
		})
		form:field({ name = "text", x = 0, y = 71, width = 250, height = 16, most = question.values.most }).focus()
		return { dialog = dialog, form = form }
	end,

	invite = byName,
	exclude = byName,
	["add-vip"] = function(question)
		return openName(question, 200, "Please enter a character name:")
	end,

	["new-channel"] = function(question)
		local values = question.values
		local dialog, form = open(question, 200, 163, "Open")
		form:text({ x = 0, y = 0, width = 200, text = "Select a channel:" })
		form:list({ name = "channel", x = 0, y = 15, width = 200, height = 104, rows = values.channels, onDouble = function()
			question.answer("join")
		end })
		form:text({ x = 0, y = 132, width = 200, text = "Open a private message channel:" })
		form:field({ name = "name", x = 0, y = 147, width = 200, height = 16, most = values.most }).focus()
		return { dialog = dialog, form = form }
	end,

	["edit-vip"] = function(question)
		local values = question.values
		local dialog, form = open(question, 250, 174, "Ok", false)
		form:text({ x = 0, y = 0, width = 250, text = values.name })
		form:line({ x = 0, y = 15, width = 250 })
		form:text({ x = 0, y = 32, width = 250, text = "Select a type:" })
		local places = {}
		for icon = 0, values.icons do
			table.insert(places, { x = icon * 20, y = 47, skin = if icon == 0 then "" else `vip-{icon}` })
		end
		form:pictures("icon", values.icon + 1, places)
		form:text({ x = 0, y = 76, width = 250, text = "Enter a short description:" })
		form:field({ name = "description", x = 0, y = 91, width = 250, height = 48, isLong = true, text = values.description, most = values.most }).focus()
		form:check({ name = "notifies", x = 0, y = 152, width = 250, text = "Notify at login", isOn = values.notifies })
		return {
			dialog = dialog, form = form,
			values = function()
				local now = form:values()
				return { icon = now.icon - 1, description = now.description, notifies = now.notifies }
			end,
			fill = function(kept)
				form:fill({ icon = kept.icon + 1, description = kept.description, notifies = kept.notifies })
			end,
		}
	end,

	mark = function(question)
		local values = question.values
		local dialog, form = open(question, 250, 97)
		form:text({ x = 0, y = 0, width = 250, text = "Enter a short description:" })
		form:field({ name = "text", x = 0, y = 15, width = 250, height = 16, text = values.text, most = values.most }).focus()
		form:text({ x = 0, y = 46, width = 250, text = "Select a type:" })
		local places = {}
		for icon = 0, values.icons - 1 do
			-- Two rows of seven, and from the fifteenth on column by column.
			local column = if icon < 14 then icon % 7 else 7 + (icon - 14) // 2
			local row = if icon < 14 then icon // 7 else (icon - 14) % 2
			table.insert(places, { x = column * 20, y = 61 + row * 20, skin = `mark-{icon}` })
		end
		form:pictures("icon", values.icon + 1, places)
		return {
			dialog = dialog, form = form,
			values = function()
				local now = form:values()
				return { icon = now.icon - 1, text = now.text }
			end,
			fill = function(kept)
				form:fill({ icon = kept.icon + 1, text = kept.text })
			end,
		}
	end,

	["ignore-list"] = function(question)
		local values = question.values
		local dialog: any, form: any
		local ignored: any, allowed: any
		local used: any -- the list that has the keys
		local steps: { [string]: number } = { Up = -1, Down = 1 }
		dialog, form = open(question, 498, 272, "Ok", false, function(key: string)
			if key == "Return" then
				used.endEdit()
			elseif steps[key] then
				used.move(steps[key])
			end
		end)
		local onIgnored: (name: string) -> (), onAllowed: (name: string) -> ()
		local note = question.note
		form = corelib.form(dialog.content, function(name: string)
			onIgnored(name)
			onAllowed(name)
			note()
		end)
		form:check({ name = "ignores", x = 0, y = 0, width = 242, text = "Activate Ignore List", isOn = values.ignores })
		form:text({ x = 0, y = 35, width = 242, text = "Characters you wish to ignore:" })
		ignored, onIgnored = names(form, 0, values.ignored, values.most, "Ignore Permanently", function()
			if allowed then
				allowed.endEdit()
			end
			used = ignored
		end, note)
		form:text({ x = 0, y = 197, width = 242, text = "Global settings for ignoring messages:" })
		form:check({ name = "ignoresYelling", x = 0, y = 215, width = 242, text = "Ignore Yelling", isOn = values.ignoresYelling })
		form:check({ name = "ignoresPrivate", x = 0, y = 250, width = 242, text = "Ignore Private Messages", isOn = values.ignoresPrivate })
		form:check({ name = "allows", x = 256, y = 0, width = 242, text = "Activate White List", isOn = values.allows })
		form:text({ x = 256, y = 35, width = 242, text = "Characters you allow to message you:" })
		allowed, onAllowed = names(form, 256, values.allowed, values.most, "Allow Permanently", function()
			ignored.endEdit()
			used = allowed
		end, note)
		form:text({ x = 256, y = 197, width = 242, text = "Global settings for allowing messages:" })
		form:check({ name = "allowsVips", x = 256, y = 215, width = 242, text = "Allow VIPs to message you", isOn = values.allowsVips })
		used = ignored

		local boxes = { "ignores", "ignoresYelling", "ignoresPrivate", "allows", "allowsVips" }
		return {
			dialog = dialog, form = form,
			values = function(isAnswer)
				if isAnswer then
					ignored.endEdit()
					allowed.endEdit()
				end
				local now, all = form:values(), { ignored = {}, allowed = {} }
				for _, name in boxes do
					all[name] = now[name]
				end
				for list, its in { ignored = ignored.get(), allowed = allowed.get() } do
					for _, name in its do
						if name.name ~= "" and name.name ~= "new entry" then
							table.insert(all[list], { name = name.name, isForever = name.isForever })
						end
					end
				end
				return all
			end,
			fill = function(kept)
				form:fill(kept)
				ignored.set(kept.ignored)
				allowed.set(kept.allowed)
			end,
		}
	end,
}

local show = corelib.asks(kinds)
for name in kinds do
	dialogs.claim(name, function(asked)
		show(asked)
	end)
end
