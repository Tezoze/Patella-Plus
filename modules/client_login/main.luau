--!strict
-- The login window and the character list. What the player types into the secret fields goes straight to the client: no module
-- ever has it, or can choose the server that gets it. Here is only where they stand.

local corelib = modules.require("corelib")
local addParts = modules.require("client_dialogs").addParts

type Question = { values: any, answer: (button: string) -> (), note: () -> () }

local OK, CANCEL = { id = "ok", text = "Ok", key = "Return" }, { id = "cancel", text = "Cancel", key = "Escape" }
local WIDTH = 200
local LEFT, FIELD, ROW = 114, 86, 29 -- the fields' place and width, and from one to the next

-- What the builder of the client has fixed isn't in values, and has no row.
local function login(question: Question): any
	local values = question.values
	local rows = (if values.versions then 1 else 0) + (if values.asksForServer then 1 else 0)
	local boxes = (if values.remembers == nil then 0 else 1) + (if values.remembersPassword == nil then 0 else 1)
	local dialog = corelib.dialog({
		title = values.title, width = WIDTH, height = rows * ROW + 86 + (if boxes == 0 then 0 else 8 + 22 * boxes),
		buttons = { OK, CANCEL }, onButton = question.answer,
	})
	local form: any
	local remembersAccount: any, remembersPassword: any = nil, nil
	form = corelib.form(dialog.content, function(name: string)
		-- No password without its account.
		if remembersAccount and remembersPassword then
			if name == "remembers" and not remembersAccount.get() then
				remembersPassword.set(false)
			elseif name == "remembersPassword" and remembersPassword.get() then
				remembersAccount.set(true)
			end
		end
		question.note()
		if name == "version" then
			question.answer("version") -- the client reads its files at once
		end
	end)

	local y = 0
	local function row(text: string): Element
		local element = form:text({ x = 0, y = y + 2, width = LEFT - 7, text = text })
		y += ROW
		return element
	end
	local fields: { [string]: any } = {}
	local version: any = nil
	if values.versions then
		row("Client version:")
		version = form:dropdown({ name = "version", x = LEFT, y = y - ROW, width = FIELD, choices = values.versions, chosen = values.version })
	end
	if values.asksForServer then
		row("Server:")
		fields.server = form:secret({ secret = "server", x = LEFT, y = y - ROW, width = FIELD, height = 16 })
	end
	local account = row("")
	fields.account = form:secret({ secret = "account", x = LEFT, y = y - ROW, width = FIELD, height = 16 })
	row("Password:")
	fields.password = form:secret({ secret = "password", x = LEFT, y = y - ROW, width = FIELD, height = 16 })
	form:text({ x = 0, y = y, width = LEFT, height = 28, text = "If you don't have\nan account yet:" })
	form:button({ x = LEFT, y = y + 4, class = "large", id = "account", text = "Create Account", onClick = function()
		question.answer("account")
	end })
	y += 36
	if values.remembers ~= nil then
		remembersAccount = form:check({ name = "remembers", x = 0, y = y, width = WIDTH, text = "Remember account", isOn = values.remembers })
		y += 22
	end
	if values.remembersPassword ~= nil then
		remembersPassword = form:check({ name = "remembersPassword", x = 0, y = y, width = WIDTH, text = "Remember password", isOn = values.remembersPassword })
	end

	local asksForName: boolean? = nil
	local function update(now: any)
		if version then
			version.set(now.version)
		end
		if now.asksForName ~= asksForName then
			asksForName = now.asksForName
			account.text = if now.asksForName then "Account name:" else "Account number:"
			fields[now.focus].focus()
		end
	end
	update(values)
	return { dialog = dialog, form = form, update = update, values = function(isAnswer: boolean)
		local its = form:values()
		if not isAnswer then
			its.version = nil -- the client's own, which may have refused another one
		end
		return its
	end }
end

local function characters(question: Question): any
	local values = question.values
	local list: any
	local steps: { [string]: number } = { Up = -1, Down = 1, PageUp = -10, PageDown = 10, Home = -1000, End = 1000 }
	local dialog = corelib.dialog({
		title = values.title, width = WIDTH, height = 202, buttons = { OK, CANCEL }, onButton = question.answer,
		onKey = function(key: string)
			if steps[key] then
				list.move(steps[key])
			elseif #key == 1 then
				-- A letter: the first name that begins with it, or with a later one.
				for index, character in values.characters do
					if string.lower(string.sub(character.name, 1, 1)) >= string.lower(key) then
						list.move(index - list.selected())
						break
					end
				end
			end
		end,
	})
	local form = corelib.form(dialog.content, function()
		question.note()
	end)
	local rows = {}
	for index, character in values.characters do
		rows[index] = `{character.name} ({character.world})`
	end
	form:text({ x = 0, y = 0, width = WIDTH, text = "Select character:" })
	list = form:list({ name = "character", x = 0, y = 15, width = WIDTH, height = 146, rows = rows, selected = values.selected, onDouble = function()
		question.answer("ok")
	end })
	local status = ui.create("div", dialog.content)
	status:setStyle("position", "absolute")
	corelib.put(status, 0, 174, WIDTH, 28)
	addParts(ui.create("div", status), values.status.parts)
	return { dialog = dialog, form = form }
end

local show = corelib.asks({ login = login, characters = characters })
for _, name in { "login", "characters" } do
	dialogs.claim(name, function(asked)
		show(asked)
	end)
end
