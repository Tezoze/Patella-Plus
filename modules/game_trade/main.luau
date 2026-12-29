--!strict
-- The window of a trade with another player, as the client's own one showed it. The page is trade.rml; here is what stands in it, and
-- what a click does. The server opens the trade and may end it, the client keeps the offers: all that is shown comes from
-- trades.current(). While a trade goes on there is a window for it.

local corelib = modules.require("corelib")
local interface = modules.require("game_interface")

local NAME = "trade" -- the client's for this window
local ROW = 36 -- the height of two slots beside each other
local AROUND = 38 -- the names and the buttons
local LEAST = 78
local NAME_WIDTH = 71

local data = ui.data({
	ownName = "", ownTooltip = "", partnerName = "", partnerTooltip = "",
	own = {}, partner = {}, height = 0, number = 0, hasAnswer = false, isAccepted = false,
})
local window: any = nil
local connections: { Connection } = {} -- while it is open
local isKnown = game.isInside -- outside of the game there is no trade
local isEnding = false -- the client closes the window
local pressed: number? = nil -- of the offers that "Accept" was pressed for

local function current(): Trade?
	return if isKnown then trades.current() else nil
end

-- Of the longer offer.
local function offersHeight(trade: Trade): number
	return math.max((math.max(#trade.own, #trade.partner) + 1) // 2 * ROW + 4, 38)
end

local function mostHeight(trade: Trade): number
	return math.max(AROUND + offersHeight(trade), LEAST)
end

local function refresh()
	local trade = current()
	if window == nil or trade == nil then
		return -- one that is over is closed by the client
	end
	local page = window.content:find("page") :: Element
	data.ownName, data.ownTooltip = corelib.shortened(page, trade.ownName, NAME_WIDTH)
	data.partnerName, data.partnerTooltip = corelib.shortened(page, if trade.hasAnswer then trade.partnerName else "", NAME_WIDTH)
	data.own, data.partner, data.height = trade.own, trade.partner, offersHeight(trade)
	data.number, data.hasAnswer, data.isAccepted = trade.number, trade.hasAnswer, trade.isAccepted
	window:setLimits(LEAST, mostHeight(trade), true)
end

local actions = {
	inspect = function(side: string, index: number)
		if current() then
			act.inspectTrade(side :: any, index)
		end
	end,
	press = function(number: number)
		pressed = number
	end,
	-- Only the offers that the player saw, when the button was pressed and still when it was let go.
	accept = function(number: number)
		local trade = current()
		local isSame = trade and trade.number == number and pressed == number
		pressed = nil
		if trade and isSame and trade.hasAnswer and not trade.isAccepted then
			act.acceptTrade(trade.number)
		end
	end,
	close = function()
		if window then
			window:close()
		end
	end,
}

-- isRefused: it was closed, but the trade goes on.
local function open(place: Place?, isRefused: boolean?)
	local trade = current()
	if window or trade == nil then
		return -- it is over already
	end
	local its: any = corelib.window({
		id = NAME, title = "Trade", icon = "icon-trade",
		file = "trade.rml", data = data, actions = actions,
		height = if place and place.height then place.height else mostHeight(trade), minHeight = LEAST, maxHeight = mostHeight(trade),
		canFloat = options.get("floatingWindows"),
	})
	window = its
	local function onClose()
		for _, connection in connections do
			connection:stop()
		end
		connections, window = {}, nil
		if isEnding or current() == nil then
			return
		elseif not pcall(client.close, NAME) then
			-- That needs a press. Floating it pushes no other window out.
			open({ isFloating = true, x = its.x, y = its.y } :: any, true)
		end
	end
	;(interface.showWindow or corelib.showAlone)(its, place, isRefused)
	if its.isClosed then
		onClose()
		return
	end
	its:onClose(onClose)
	-- Before it has a size no text has a width.
	table.insert(connections, (its.content:find("page") :: Element):on("resize", refresh))
	table.insert(connections, trades.onChange(refresh))
	refresh()
end

client.claim(NAME, function(isOpen, place)
	if isOpen then
		open(place)
	elseif window then
		isEnding = true
		window:close()
		isEnding = false
	end
end)

game.onEnter(function()
	isKnown = true
	refresh()
end)
-- A window that is open when the game ends stays as it is, behind the box that says why.
game.onLeave(function()
	isKnown = false
end)

return {}
