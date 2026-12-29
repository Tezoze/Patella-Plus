--!strict
-- The window of a trade with an NPC, from 8.60 on, as the client's own one showed it. The page is npctrade.rml; here is what stands
-- in it, and what a click does. The server opens the trade and may end it; the client keeps the wares and counts what the player can
-- buy and sell: all that comes from trades.npc(). Only the tab, the ware and the amount that the player has chosen are kept here.

local corelib = modules.require("corelib")
local interface = modules.require("game_interface")

local NAME = "npc-trade" -- the client's for this window
local LINE = 14 -- the height of a ware
local AROUND = 28 + 66 -- the tabs and the summary
local LEAST = 142 -- with three wares
local BACKPACK = 20 -- what one costs

type Row = { key: string, text: string, isPoor: boolean }

local data = ui.data({
	isBuying = true, buyTooltip = "", sellTooltip = "",
	wares = {}, selected = "",
	id = 0, count = 0, label = "", isLabelOnTop = false, amount = "0", price = "0", money = "0", offer = "", isFixed = true,
})
local window: any = nil
local bar: Element? = nil -- for the amount, while the window is open
local connections: { Connection } = {} -- while it is open
local isKnown = game.isInside -- outside of the game there is no trade
local isEnding = false -- the client closes the window

-- What the player has chosen.
local isBuying = true
local chosen: { id: number, data: number, key: string }? = nil
local amount = 0
local barMost = 1 -- the bar's end
local shown: { Row } = {} -- as the page has it
local pressed: string? = nil -- what "Ok" would have done when the mouse was pressed

local function current(): NpcTrade?
	return if isKnown then trades.npc() else nil
end

-- ---- The wares of the tab that is shown ----

-- The number is another one for other wares: a click on what was there means none of them.
local function keyOf(trade: NpcTrade, index: number): string
	return `{trade.number}/{index}`
end

local function priceOf(ware: Ware): number
	return if isBuying then ware.buyPrice else ware.sellPrice
end

local function mostOf(ware: Ware): number
	return if isBuying then ware.maxBuy else ware.maxSell
end

local function countOf(trade: NpcTrade): number
	local count = 0
	for _, ware in trade.wares do
		if priceOf(ware) > 0 then
			count += 1
		end
	end
	return count
end

local function mostHeight(trade: NpcTrade): number
	return math.max(AROUND + countOf(trade) * LINE + 6, LEAST)
end

-- In the player's order: what decides first, then the name.
local function sorted(trade: NpcTrade): { { ware: Ware, key: string } }
	local order = if isBuying then trade.sortBuy else trade.sortSell
	local list: { any } = {}
	for index, ware in trade.wares do
		if priceOf(ware) > 0 then
			local rank = 0
			if order == "price" then
				rank = priceOf(ware)
			elseif order == "weight" then
				rank = ware.weight
			elseif order == "amount" then
				rank = -ware.owned -- the most first
			end
			table.insert(list, { ware = ware, key = keyOf(trade, index), rank = rank, name = string.lower(ware.name), index = index })
		end
	end
	table.sort(list, function(one, other)
		if one.rank ~= other.rank then
			return one.rank < other.rank
		elseif one.name ~= other.name then
			return one.name < other.name
		end
		return one.index < other.index
	end)
	return list
end

local function textOf(ware: Ware): string
	return string.format("%s: %d gold, %d.%02d oz", ware.name, priceOf(ware), ware.weight // 100, ware.weight % 100)
end

local function isSame(rows: { Row }, others: { Row }): boolean
	if #rows ~= #others then
		return false
	end
	for index, row in rows do
		local other = others[index]
		if row.key ~= other.key or row.text ~= other.text or row.isPoor ~= other.isPoor then
			return false
		end
	end
	return true
end

-- ---- What is chosen ----

-- An NPC may list the same twice, for buying and for selling or at two prices. The clicked one, if it is in this tab and these are
-- still its wares; else the first that is the same item.
local function chosenWare(trade: NpcTrade): (Ware?, string)
	local its = chosen
	local first: Ware?, firstKey = nil, ""
	for index, ware in if its then trade.wares else {} do
		if its and ware.id == its.id and ware.data == its.data and priceOf(ware) > 0 then
			local key = keyOf(trade, index)
			if key == its.key then
				return ware, key
			elseif first == nil then
				first, firstKey = ware, key
			end
		end
	end
	return first, firstKey
end

local function choose(ware: Ware?, key: string)
	-- The same item keeps its amount.
	if ware == nil or chosen == nil or chosen.id ~= ware.id then
		amount = if isBuying then 1 else math.huge
	end
	chosen = if ware then { id = ware.id, data = ware.data, key = key } else nil
end

-- In this order the bar never stands beyond its end: it would go there by itself, and tell so as if the player had moved it.
local function setBar(value: number, most: number)
	local its = bar
	if its == nil then
		return
	elseif value <= barMost then
		its:setAttribute("value", value)
		its:setAttribute("max", most)
	else
		its:setAttribute("max", most)
		its:setAttribute("value", value)
	end
	barMost = most
end

local function showSummary(trade: NpcTrade)
	local ware = chosenWare(trade)
	local most = if ware then mostOf(ware) else 0
	amount = if most > 0 then math.clamp(amount, 1, most) else 0
	setBar(math.max(amount, 1), math.max(most, 1))
	local total = 0
	if ware then
		total = priceOf(ware) * amount
		if isBuying and trade.withBackpacks then
			total += math.ceil(amount / ware.perBackpack) * BACKPACK
		end
	end
	data.isFixed = most <= 1
	data.id, data.count = if ware then ware.id else 0, if ware then ware.data else 0
	data.label, data.isLabelOnTop = if ware then ware.label else "", ware ~= nil and ware.isLabelOnTop
	data.amount = string.format("%d", amount)
	data.price, data.money = string.format("%d", total), string.format("%d", trade.money)
	local verb = if isBuying then "buy" else "sell"
	data.offer = if ware and amount > 0
		then string.format("%s %dx %s for %d gold", if isBuying then "Buy" else "Sell", amount, ware.name, total)
		else `Please select an item you want to {verb}`
end

local function refresh()
	local trade = current()
	if window == nil or trade == nil then
		return -- one that is over is closed by the client
	end
	choose(chosenWare(trade))
	local rows: { Row } = {}
	for index, its in sorted(trade) do
		rows[index] = { key = its.key, text = textOf(its.ware), isPoor = mostOf(its.ware) < 1 }
	end
	if not isSame(rows, shown) then
		data.wares, shown = rows, rows
	end
	data.selected, data.isBuying = if chosen then chosen.key else "", isBuying
	data.buyTooltip = if isBuying then "You are currently buying items from the NPC" else "Buy items from the NPC"
	data.sellTooltip = if isBuying then "Sell items to the NPC" else "You are currently selling items to the NPC"
	showSummary(trade)
	window:setLimits(LEAST, mostHeight(trade), true)
end

-- ---- What a click does ----

local actions = {
	show = function(isForBuying: boolean)
		if current() then
			isBuying = isForBuying
			refresh()
		end
	end,
	select = function(key: string)
		local trade = current()
		for index, ware in if trade then trade.wares else {} do
			if trade and keyOf(trade, index) == key then
				choose(ware, key)
				refresh()
				return
			end
		end
	end,
	menu = function()
		if not current() then
			return
		end
		local isOpened, problem = pcall(ui.npcTradeMenu, isBuying)
		if not isOpened and not string.find(tostring(problem), "another menu or dialog is open", 1, true) then
			error(problem, 0)
		end
	end,
	look = function()
		local trade = current()
		local ware = if trade then chosenWare(trade) else nil
		if ware then
			act.lookAtWare(ware)
		end
	end,
	press = function(offer: string)
		pressed = offer
	end,
	-- Only what the button said when it was pressed: until it was let go the wares may have changed.
	confirm = function()
		local offer = pressed
		pressed = nil
		refresh()
		local trade = current()
		local ware = if trade then chosenWare(trade) else nil
		if ware == nil or amount < 1 or data.offer ~= offer then
			return
		elseif isBuying then
			act.buyWare(ware, amount)
		else
			act.sellWare(ware, amount)
		end
	end,
}

-- ---- The window ----

-- isRefused: it was closed, but the trade goes on.
local function open(place: Place?, isRefused: boolean?)
	local trade = current()
	if window or trade == nil then
		return -- it is over already
	end
	if not isRefused then
		isBuying, chosen = true, nil
	end
	shown, data.wares, pressed = {}, {}, nil
	local most = mostHeight(trade)
	local its: any = corelib.window({
		id = NAME, title = "NPC Trade", icon = "icon-trade",
		file = "npctrade.rml", data = data, actions = actions,
		height = if place and place.height then place.height else most, minHeight = LEAST, maxHeight = most,
		canFloat = options.get("floatingWindows"),
	})
	window = its
	local itsBar = its.content:find("bar") :: Element
	bar, barMost = itsBar, 1
	table.insert(connections, itsBar:on("change", function(event)
		local now, value = current(), tonumber(event.value)
		if now and value then
			amount = math.round(value)
			showSummary(now)
		end
	end))
	table.insert(connections, trades.onNpcChange(refresh))
	local function onClose()
		for _, connection in connections do
			connection:stop()
		end
		connections, window, bar = {}, nil, nil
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
	refresh()
end

-- The client calls it twice: at first without wares, for the least height, and with them when it has made room.
client.claim(NAME, function(isOpen, place)
	if not isOpen then
		if window then
			isEnding = true
			window:close()
			isEnding = false
		end
	elseif window then
		refresh()
		local trade = current()
		if trade then
			window:setHeight(mostHeight(trade))
		end
	else
		open(place)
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
