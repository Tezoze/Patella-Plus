--!strict
-- The window of a question of the client: in the middle, in front of all else, with its buttons at the bottom right. It is on the
-- screen until close. As large as what is in it, or with a width and a height for that.

local check = require("check")

local LEFT, TOP, RIGHT, BOTTOM = 18, 32, 18, 60 -- the frame around the content

export type Button = { id: string, text: string, key: string? } -- key: "Return" or "Escape"
export type Options = {
	title: string,
	class: string?, -- of the content, for your style sheet
	width: number?, height: number?, -- of the content
	buttons: { Button }, -- the last one is at the right
	onButton: (id: string) -> (),
	onKey: ((key: string) -> ())?, -- the keys that are no button's
}

local Dialog = {}
Dialog.__index = Dialog

type Fields = {
	content: Element, -- put yours here
	root: Element, title: Element,
	buttons: { [string]: Element },
	isShut: { [string]: boolean },
	isOpen: boolean,
	x: number?, y: number?, -- where the player has moved it to
}
export type Dialog = setmetatable<Fields, typeof(Dialog)>

local layer = ui.create("div")
layer:setClass("corelib-dialogs", true)
layer:setStyle("pointer-events", "none")
local open: { [Dialog]: boolean } = {}

local function place(dialog: Dialog)
	local screen, box = layer:box(), dialog.root:box()
	if screen == nil or box == nil then
		return -- it isn't laid out yet: "resize" comes then
	end
	-- One that is larger than the client's window shows its upper left corner.
	local mostX, mostY = math.max(screen.width - box.width, 0), math.max(screen.height - box.height, 0)
	local x = if dialog.x then math.clamp(dialog.x, 0, mostX) else math.max(screen.width // 2 - box.width // 2, 0)
	local y = if dialog.y then math.clamp(dialog.y, 0, mostY) else math.max(screen.height // 2 - box.height // 2, 0)
	dialog.root:setStyle("left", `{screen.x + x}px`)
	dialog.root:setStyle("top", `{screen.y + y}px`)
	dialog.root:setStyle("opacity", 1)
end

layer:on("resize", function()
	for dialog in open do
		place(dialog)
	end
end)

function Dialog.close(self: Dialog)
	if self.isOpen then
		self.isOpen = false
		open[self] = nil
		self.root:remove()
	end
end

-- What is wrong with what the player has chosen, in the place of the title.
function Dialog.setProblem(self: Dialog, text: string)
	self.title.text = check.text(text, "text")
	self.title:setClass("problem", true)
end

function Dialog.setTitle(self: Dialog, text: string)
	self.title.text = check.text(text, "text")
end

-- A button that can't be pressed has no key either.
function Dialog.setButton(self: Dialog, id: string, isUsable: boolean)
	local button = self.buttons[id]
	if button and self.isShut[id] == isUsable then
		self.isShut[id] = not isUsable
		button:setClass("shut", not isUsable)
	end
end

function Dialog.setButtonText(self: Dialog, id: string, text: string)
	self.buttons[id].text = check.text(text, "text")
end

return function(options: Options): Dialog
	options = check.options(options)
	local title, onButton = check.text(options.title, "title"), check.handler(options.onButton, "onButton")
	local onKey = if options.onKey then check.handler(options.onKey, "onKey") else nil

	local root = ui.load("dialog.rml", { parent = layer })
	root:setStyle("pointer-events", "auto")
	local content = root:find("content") :: Element
	local dialog: Dialog = setmetatable({
		root = root, content = content, title = root:find("title") :: Element,
		buttons = {}, isShut = {}, isOpen = true, x = nil, y = nil,
	}, Dialog) :: any
	open[dialog] = true
	dialog.title.text = title
	if options.class then
		content:setClass(options.class, true)
	end
	if options.width then
		content:setStyle("width", `{check.number(options.width, "width")}px`)
	end
	if options.height then
		content:setStyle("height", `{check.number(options.height, "height")}px`)
	end

	local function press(id: string)
		if dialog.isOpen and not dialog.isShut[id] then
			modules.call(onButton, id)
		end
	end
	local byKey: { [string]: string } = {}
	for index, its in options.buttons do
		local button = ui.create("button", root)
		button.text = its.text
		button:setAttribute("id", `button-{its.id}`)
		button:setStyle("right", `{13 + (#options.buttons - index) * 53}px`)
		dialog.buttons[its.id], dialog.isShut[its.id] = button, false
		if its.key then
			byKey[its.key] = its.id
		end
		button:on("click", function()
			press(its.id)
		end)
	end
	root:on("key", function(event)
		local id = byKey[event.value]
		if id then
			press(id)
		elseif onKey then
			modules.call(onKey, event.value)
		end
	end)

	-- The upper edge moves it.
	local gripX, gripY = 0, 0
	local grip = root:find("grip") :: Element
	grip:on("mousedown", function(event)
		local box, screen = root:box(), layer:box()
		if box and screen then
			gripX, gripY = event.x - box.x + screen.x, event.y - box.y + screen.y
		end
	end)
	grip:on("drag", function(event)
		dialog.x, dialog.y = event.x - gripX, event.y - gripY
		place(dialog)
	end)

	root:on("resize", function()
		place(dialog)
	end)
	ui.setFront(root)
	return dialog
end
