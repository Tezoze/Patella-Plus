--!strict
-- The row of small buttons in the panel. The client's four are in the table below; other modules add more with add, which come under
-- them, four in a row; those of mods stand last. From 10.98 on the client's are pictures, and there are more. The page is buttons.rml.

local interface: any = modules.require("game_interface")

local NAME = "buttons" -- the client's for this row
local HEIGHT = 26 -- of the row with one line of buttons
local LINE = 23 -- what each more adds
local TOP = 3
local LEFT = { 8, 45, 82, 124 }
-- 10.98's row, by the button's id: unjustified is that of its module.
local PICTURES: { [string]: { left: number, picture: string } } = if game.has("store") then {
	skills = { left = 8, picture = "skills" }, battle = { left = 30, picture = "battle" }, vip = { left = 52, picture = "vip" },
	quests = { left = 74, picture = "quests" }, unjustified = { left = 96, picture = "kills" }, options = { left = 124, picture = "options" },
	logout = { left = 146, picture = "leave" },
} else {}
local hasPictures = next(PICTURES) ~= nil

type Button = { id: string, text: string, tooltip: string, isPressed: boolean, onClick: () -> () }

-- Looks pressed while its window is open.
type OfWindow = { button: Button, name: "skills" | "battle" | "vip", open: string, close: string }
local ofWindows: { OfWindow } = {}
local buttons: { Button } = {}

local function addOfWindow(name: "skills" | "battle" | "vip", text: string, what: string)
	local button: Button = { id = name, text = text, tooltip = "", isPressed = false, onClick = function() client.toggle(name) end }
	table.insert(buttons, button)
	table.insert(ofWindows, { button = button, name = name, open = "Open " .. what, close = "Close " .. what })
end

addOfWindow("skills", "Skills", "skills window (Ctrl+S)")
addOfWindow("battle", "Battle", "battle window (Ctrl+B)")
addOfWindow("vip", "VIP", "VIP window (Ctrl+P)")
table.insert(buttons, {
	id = "logout", text = "Logout", tooltip = "Leave the game (Ctrl+Q or Ctrl+L)", isPressed = false,
	onClick = function() client.run("askLogout") end,
})
if hasPictures then
	for id, tooltip in { quests = "Open quest log", options = "Open options" } do
		table.insert(buttons, { id = id, text = "", tooltip = tooltip, isPressed = false, onClick = function() client.run(id) end })
	end
end

-- ---- The row ----

local data = ui.data({ buttons = {}, hasPictures = hasPictures })
local row: { setHeight: (height: number) -> (), remove: () -> () }? = nil -- while the game is open

local ofMods: { Button } = {} -- in this game

-- How many stand four in a row.
local function inLines(): number
	local count = #buttons + #ofMods
	for _, its in buttons do
		if PICTURES[its.id] then
			count -= 1
		end
	end
	return count
end

local function height(): number
	return HEIGHT + ((inLines() + 3) // 4 - if hasPictures then 0 else 1) * LINE
end

local function askMods()
	ofMods = {}
	for index, its in if game.isInside then ui.modButtons() else {} do
		ofMods[index] = {
			id = `mod {its.number}`, text = its.text, tooltip = if its.tooltip == "" then its.mod else `{its.tooltip} ({its.mod})`, isPressed = false,
			onClick = function() ui.pressModButton(its.number) end,
		}
	end
end

-- The page has it all anew: that happens only when the player or a module does something.
local function refresh()
	for _, its in ofWindows do
		its.button.isPressed = client.isOpen(its.name)
		its.button.tooltip = if its.button.isPressed then its.close else its.open
	end
	local all, shown = table.clone(buttons), {}
	table.move(ofMods, 1, #ofMods, #all + 1, all)
	local place = if hasPictures then 4 else 0 -- the next one's, from 0 on
	for index, its in all do
		local own = PICTURES[its.id]
		shown[index] = {
			id = its.id, text = if own then "" else its.text, tooltip = its.tooltip, isPressed = its.isPressed, picture = if own then own.picture else "",
			isWide = its.id == "logout" and not own, left = if own then own.left else LEFT[place % 4 + 1], top = if own then TOP else TOP + place // 4 * LINE,
		}
		if not own then
			place += 1
		end
	end
	data.buttons = shown
	if row then
		row.setHeight(height())
	end
end

local function find(id: string): number?
	for index, its in buttons do
		if its.id == id then
			return index
		end
	end
	return nil
end

-- When a button goes the next one comes into its place: a click is for the one that the mouse was pressed on.
local pressed: string? = nil

local actions = {
	press = function(id: string)
		pressed = id
	end,
	click = function(id: string)
		if id ~= pressed then
			return
		end
		local index = find(id)
		if index then
			modules.call(buttons[index].onClick) -- a mistake in it is told as its module's
			return
		end
		for _, its in ofMods do
			if its.id == id then
				its.onClick()
			end
		end
	end,
}

-- Another screen may have no place for them: then there are none, and the keys do the same.
local hasPlace = interface.addPanelRow ~= nil
if hasPlace then
	client.claim(NAME, function(isOpen)
		if row then
			row.remove()
			row = nil
		end
		if isOpen then
			askMods()
			refresh()
			local element = ui.load("buttons.rml", { parent = interface.panelRows, data = data, actions = actions })
			row = interface.addPanelRow({ name = NAME, element = element, height = height() })
		end
	end)
else
	print("this screen has no place for the buttons: it gives no addPanelRow")
end

client.onOpenChange(refresh)
ui.onModButtons(function()
	askMods()
	refresh()
end)

-- ---- For the other modules ----

type Options = { id: string, text: string, tooltip: string?, onClick: () -> () }
type Handle = { setPressed: (isPressed: boolean) -> (), setTooltip: (text: string) -> (), remove: () -> () }

local CALLER = 3 -- for error: who has called the function that asks here

local function check(value: any, name: string, least: number, most: number)
	if type(value) ~= "string" then
		error(`{name} must be a text`, CALLER)
	elseif #value < least or #value > most then
		error(`{name} must be a text of {if least > 0 then `{least} to` else "at most"} {most} bytes`, CALLER)
	elseif not utf8.len(value) then
		error(`{name} must be valid UTF-8`, CALLER)
	end
end

-- Where the page can't show what has changed, that is taken back: else no later change would come through.
local function refreshOr(undo: () -> ())
	local isGood, problem = pcall(refresh)
	if not isGood then
		undo()
		pcall(refresh)
		error(problem, CALLER)
	end
end

return {
	-- Adds a button below the client's. id: a name of its own. The button is 34 pixels wide: about six letters. A click calls onClick,
	-- which may do one action. What this gives changes the button later; it is there until remove, also in the next game.
	add = function(options: Options): Handle
		if type(options) ~= "table" then
			error("options must be a table", 2)
		end
		local id, text, tooltip, onClick = options.id, options.text, options.tooltip, options.onClick
		check(id, "id", 1, 200)
		check(text, "text", 0, 200)
		if tooltip ~= nil then
			check(tooltip, "tooltip", 0, 1000)
		end
		if type(onClick) ~= "function" then
			error("onClick must be a function", 2)
		elseif debug.info(onClick :: (...any) -> ...any, "s") == "[C]" then
			error("onClick must be a function of your own file: give it one that calls the client's", 2)
		elseif find(id) then
			error(`there is a button "{id}" already`, 2)
		end
		local button: Button = { id = id, text = text, tooltip = tooltip or "", isPressed = false, onClick = onClick }
		table.insert(buttons, button)
		refreshOr(function()
			table.remove(buttons)
		end)
		return {
			setPressed = function(isPressed)
				if type(isPressed) ~= "boolean" then
					error("isPressed must be true or false", 2)
				end
				button.isPressed = isPressed
				refresh()
			end,
			setTooltip = function(now)
				check(now, "text", 0, 1000)
				local before = button.tooltip
				button.tooltip = now
				refreshOr(function()
					button.tooltip = before
				end)
			end,
			remove = function()
				local index = table.find(buttons, button)
				if index then
					table.remove(buttons, index)
					refresh()
				end
			end,
		}
	end,
}
