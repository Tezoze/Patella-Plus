--!strict
-- The console: the channels, what was said there, and the line that you write. The page is console.rml, its tabs are tabs.luau's. The
-- client keeps the channels, writes their lines into <chat>, and reads what you send ("#y text", "*name* text"). Its are also the texts
-- of F1 to F12 and the walking with W, A, S and D, so they do what they do without this module, too.

local interface: any = modules.require("game_interface")
local tabs = require("tabs")

local NAME = "console" -- the client's for this window
local LEAST = 106 -- its height
local MOST_SENT = 1000 -- lines that are kept
local LOUDER = { say = "yell", yell = "whisper", whisper = "say" } -- what a click makes of it

local data = ui.data({
	channel = "", canClose = false, canWrite = false, hasVolume = false, showsServerMessages = false,
	volume = "say", isThrottled = false, isWalking = false, hasWasd = not options.isForced("wasdWalking"),
})
local current: Chat? = nil
local page: Element? = nil -- while the game's window is there
local line: Element? = nil

-- ---- The line ----

local sent: { string } = {}
local place = 0 -- so many lines back; 0: the player writes, and nothing older is there

local function setLine(now: string)
	if line then
		line:setAttribute("value", now)
	end
end

local function keep(what: string)
	if what ~= "" and sent[#sent] ~= what then
		table.insert(sent, what)
		if #sent > MOST_SENT then
			table.remove(sent, 1)
		end
	end
	place = 0
end

-- One step below the newest keeps what the player was writing, for later.
local function older(_: string)
	if place < #sent then
		place += 1
		setLine(sent[#sent + 1 - place])
	end
end

local function newer(text: string)
	if place > 0 then
		place -= 1
		setLine(if place > 0 then sent[#sent + 1 - place] else "")
	else
		keep(text)
		setLine("")
	end
end

-- An empty one turns the walking on. The client has emptied the line, and asks here which channel is in front now: the keys may come
-- faster than chats.onChange.
local function send(text: string)
	local key = chats.current()
	if key == nil then
		return
	end
	local isDone, nextLine = pcall(chats.send, key, text)
	if not isDone then
		setLine(text)
		if not string.find(tostring(nextLine), "dialog is open", 1, true) then
			error(nextLine, 0)
		end
	elseif nextLine then -- nil: your account's data was in it, and nobody keeps that
		keep(text)
		if nextLine ~= "" then
			setLine(nextLine)
		end
	end
end

local lineKeys: { [string]: (text: string) -> () } = {
	Return = send,
	Up = older,
	Down = newer,
	Tab = function() tabs.step(1) end,
	["Shift+Tab"] = function() tabs.step(-1) end,
}

chats.onHotkey(keep)

-- ---- The channel in front, and the buttons ----

local function refresh()
	if page == nil then
		return
	end
	local all, key = chats.all(), chats.current()
	current = nil
	for _, chat in all do
		if chat.key == key then
			current = chat
			data.channel = chat.key
			data.canClose, data.canWrite, data.hasVolume = chat.canClose, chat.canWrite, chat.hasVolume
			data.showsServerMessages = chat.showsServerMessages
		end
	end
	data.volume, data.isThrottled = chats.volume(), chats.isThrottled()
	data.isWalking = options.get("wasdWalking")
	tabs.refresh(all, key or "")
end

local function close()
	if current and current.canClose then
		chats.close(current.key)
	end
end

local function toggleServerMessages()
	if current and current.canClose then
		chats.setServerMessages(current.key, not current.showsServerMessages)
	end
end

local function open()
	client.run("channels")
end

local function ignore()
	client.run("ignoreList")
end

local actions = {
	close = close, toggleServerMessages = toggleServerMessages, open = open, ignore = ignore,
	turnVolume = function()
		chats.setVolume((LOUDER :: any)[chats.volume()])
	end,
	toggleWasd = function()
		options.set("wasdWalking", not options.get("wasdWalking"))
	end,
}

-- ---- The window ----

local function hide()
	if page then
		page:remove()
		page, line, current = nil, nil, nil
		interface.hideConsole()
	end
	sent, place = {}, 0
end

local function show(itsPlace: Place?)
	hide()
	local root = ui.load("console.rml", {
		parent = interface.showConsole({ minHeight = LEAST, place = itsPlace }), data = data, actions = actions,
	})
	page = root
	local field = root:find("line") :: Element
	line = field
	field:on("key", function(event)
		lineKeys[event.value](event.text or "")
	end)
	local window = root:find("console-window") :: Element
	tabs.begin(root)
	local function measure()
		local box = window:box()
		if box then
			tabs.setWidth(box.width)
			window:setStyle("decorator", `skin(console {-box.y}px)`) -- the stone goes on from the top of the screen
		end
	end
	window:on("resize", measure)
	window:on("move", measure)
	measure()
	refresh()
end

-- Another screen may have no place for it.
if interface.showConsole then
	client.claim(NAME, function(isOpen, itsPlace)
		if isOpen then
			show(itsPlace)
		else
			hide()
		end
	end)
	chats.onChange(refresh)
	options.onChange(function(name)
		if name == "wasdWalking" then
			refresh()
		elseif name == "classicClient" then
			data.hasWasd = not options.isForced("wasdWalking")
		end
	end)

	local function bind(key: string, label: string, act: () -> ())
		keys.bind(key, label, function()
			if page then
				act()
			end
		end)
	end
	bind("Ctrl+E", "Close the channel", close)
	bind("Ctrl+M", "Server messages in the channel", toggleServerMessages)
	bind("Ctrl+O", "Open a channel", open)
	bind("Ctrl+I", "Ignore list", ignore)
	bind("Ctrl+K", "Hotkey options", function() client.run("hotkeyOptions") end)
	bind("Ctrl+D", "Default channel", function() chats.show("default") end)
else
	print("this screen has no place for the console: it gives no showConsole")
end

return {
	-- Puts a text into the line in place of what is there, for the player to go on with.
	write = function(text: string)
		if type(text) ~= "string" then
			error("text must be a text", 2)
		end
		setLine(text)
	end,
}
