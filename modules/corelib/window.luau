--!strict
-- A window as the modules have it: how it is made, and what they can ask of it.
-- layout.luau knows where the windows are, mouse.luau what the mouse does with them, window.rml is the frame.

local check = require("check")
local layout = require("layout")
local listen = require("mouse")

local FRAME = layout.FRAME
local WIDTH = 176 -- of a window that floats for the first time

export type Options = {
	id: string?, -- the element's, for find and for style sheets
	title: string?,
	titleTooltip: string?,
	icon: (string | number)?, -- a skin's name, or an item's number
	file: string?, -- of your module; it goes into content
	data: any,
	actions: { [string]: (...any) -> () }?,
	height: number?, -- this and the next two are the content's, without the frame
	minHeight: number?,
	maxHeight: number?,
	width: number?, -- while it floats
	canFloat: boolean?, -- the player can pull it out of its column
	hasUp: boolean?, -- see onUp
}

local Window = {}
Window.__index = Window

type Fields = layout.Window & {
	content: Element, -- put yours here
	title: Element, icon: Element, up: Element,
	upHandlers: { () -> () },
}
export type Window = setmetatable<Fields, typeof(Window)>

local function sizesOf(height: number, least: number, most: number?): layout.Sizes
	local lowest = math.max(least, 0) + FRAME
	local highest = if most then math.max(most + FRAME, lowest) else math.huge
	return { height = math.clamp(height + FRAME, lowest, highest), least = lowest, most = highest }
end

-- ---- The frame ----

local function showTitle(window: Window, title: string, tooltip: string)
	window.title.text = title
	window.title:setAttribute("tooltip", tooltip)
end

-- What is wrong with the icon, or nil.
local function showIcon(window: Window, icon: string | number): string?
	window.icon.text = "" -- without the item that it may have
	window.icon:setStyle("decorator", nil)
	if type(icon) == "number" then
		ui.create("item", window.icon):setAttribute("id", icon)
	elseif icon ~= "" then
		local isThere, problem = pcall(window.icon.setStyle, window.icon, "decorator", `skin({icon})`)
		return if isThere then nil else tostring(problem)
	end
	return nil
end

-- ---- What a module can ask of its window. All heights are the content's ----

-- Into the column with this name. Without one it stays in its own, or goes into the first that has room for it. index: its place
-- there, 1 is the top; without one, or beyond the end, it is the last. It may get less than its height, down to minHeight; for
-- that the others get lower, and the last ones close.
function Window.dock(self: Window, name: string?, index: number?)
	if index then
		index = math.max(check.number(index, "index"), 1)
	end
	local column = if name then layout.findColumn(name) else self.column or layout.columnFor(self)
	if column == nil then
		error(if name then `there is no column "{name}"` else "there is no column", 2)
	end
	if not self.isClosed and (index or self.column ~= column) then
		layout.tell(layout.dock(self, column, index))
	end
end

-- Out of its column, with the upper left corner there. width: as wide as when it floated last, without one.
function Window.float(self: Window, x: number, y: number, width: number?)
	local left, top = check.number(x, "x"), check.number(y, "y")
	local wide = if width then check.number(width, "width") else self.floatWidth
	if not self.isClosed then
		self.floatWidth = wide
		layout.float(self, left, top)
		layout.tell({})
	end
end

function Window.setTitle(self: Window, text: string, tooltip: string?)
	text, tooltip = check.text(text, "text"), check.text(tooltip or "", "tooltip")
	if not self.isClosed then
		showTitle(self, text, tooltip or "")
	end
end

function Window.setIcon(self: Window, icon: string | number)
	icon = check.icon(icon)
	local problem = if self.isClosed then nil else showIcon(self, icon)
	if problem then
		error(problem, 2)
	end
end

-- Whether it has the button "up".
function Window.setUp(self: Window, hasUp: boolean)
	if not self.isClosed then
		self.up:setStyle("display", if hasUp then "block" else "none")
	end
end

-- Whether the player can pull it out of its column. One that floats already stays there.
function Window.setCanFloat(self: Window, canFloat: boolean)
	self.canFloat = canFloat == true
end

-- A minimized one gets it when it is restored.
function Window.setHeight(self: Window, height: number)
	height = check.number(height, "height") + FRAME
	local restored = self.restored
	if restored then
		restored.height = math.max(math.min(height, restored.most), restored.least)
	elseif not self.isClosed then
		layout.tell(layout.setHeight(self, height))
	end
end

-- keepsHeight = true: one that is higher than most stays so until it is given a height, by the mouse or because its column is
-- shared anew. One whose height stays shares nothing: it may have just opened, and others are about to make room for it.
function Window.setLimits(self: Window, least: number, most: number?, keepsHeight: boolean?)
	local height = if self.restored then self.restored.height else self.height
	local sizes = sizesOf(height - FRAME, check.number(least, "least"), if most then check.number(most, "most") else nil)
	if keepsHeight == true and height >= sizes.least then
		sizes.height = height
		if self.restored == nil and not self.isClosed then
			layout.setLimits(self, sizes.least, sizes.most)
			return
		end
	end
	if self.restored then
		self.restored = sizes
	elseif not self.isClosed then
		layout.tell(layout.setSizes(self, sizes))
	end
end

function Window.minimize(self: Window)
	if not self.isClosed then
		layout.tell(layout.setMinimized(self, true))
	end
end

function Window.restore(self: Window)
	if not self.isClosed then
		layout.tell(layout.setMinimized(self, false))
	end
end

function Window.close(self: Window)
	if not self.isClosed then
		layout.remove(self)
		layout.tell({ self })
	end
end

-- Whoever closes it: the player, a module, or another window that needs the room.
function Window.onClose(self: Window, handler: () -> ())
	table.insert(self.closeHandlers, check.handler(handler, "handler"))
end

-- It has another place or size, and the mouse has let go of it. Another place is also another index in its column.
function Window.onPlace(self: Window, handler: (place: Place) -> ())
	table.insert(self.placeHandlers, check.handler(handler, "handler"))
end

function Window.onUp(self: Window, handler: () -> ())
	table.insert(self.upHandlers, check.handler(handler, "handler"))
end

-- ---- A new window ----

-- It is on the screen when it has a place: dock or float.
local function newWindow(options: Options): Window
	options = check.options(options)
	local id = if options.id then check.text(options.id, "id") else nil
	for _, other in layout.windows do
		if id and other.id == id then
			error(`the window "{id}" is open already`, 2)
		end
	end
	local title, titleTooltip = check.text(options.title or "", "title"), check.text(options.titleTooltip or "", "titleTooltip")
	local icon = check.icon(options.icon or "")
	local floatWidth = check.number(options.width or WIDTH, "width")
	local sizes = sizesOf(
		check.number(options.height or 100, "height"),
		check.number(options.minHeight or 0, "minHeight"),
		if options.maxHeight then check.number(options.maxHeight, "maxHeight") else nil
	)

	local root = ui.load("window.rml", { parent = layout.layer })
	local function part(name: string): Element
		return root:find(name) :: Element
	end
	local window: Window = setmetatable({
		root = root, content = part("content"),
		id = id,
		title = part("title"), icon = part("icon"), up = part("up"),
		height = sizes.height, least = sizes.least, most = sizes.most, restored = nil,
		x = 0, y = 0, width = floatWidth, floatWidth = floatWidth, canFloat = options.canFloat == true,
		column = nil, isPlaced = false, isClosed = false,
		styles = {}, told = nil,
		placeHandlers = {}, closeHandlers = {}, upHandlers = {},
	}, Window) :: any
	local controls = { height = part("height"), corner = part("corner"), bar = part("bar"), minimize = part("minimize"), close = part("close") }

	root:setStyle("display", "none")
	root:setStyle("pointer-events", "auto")
	root:setClass("fixed", sizes.least == sizes.most)
	if id then
		root:setAttribute("id", id)
	end
	showTitle(window, title, titleTooltip)
	window:setUp(options.hasUp == true)
	local problem = showIcon(window, icon)
	if problem == nil and options.file then
		-- caller: the file is one of the module that has called this one.
		local inside: any = { parent = window.content, data = options.data, actions = options.actions, caller = true }
		local isLoaded, reason = pcall(ui.load, options.file, inside)
		problem = if isLoaded then nil else tostring(reason)
	end
	if problem then
		root:remove()
		error(problem, 2)
	end

	listen(window, controls)
	window.up:on("click", function()
		for _, handler in window.upHandlers do
			modules.call(handler)
		end
	end)
	table.insert(layout.windows, window)
	return window
end

return newWindow
