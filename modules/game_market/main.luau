--!strict
-- The Market of 10.98: the wares at the left, and beside them what is offered of the chosen one, what is known of it, or the player's
-- own offers and their history. The client keeps the wares, the offers and what is in the depot; here is only how it looks.

local corelib = modules.require("corelib")

type Offer = { ends: number, counter: number, name: string, amount: number, price: number, ["until"]: string, state: string }
type Ware = { id: number, name: string, owned: number }
type Side = {
	data: any, element: Element,
	title: Element,
	offers: { [string]: Offer },
	chosen: string,
	bar: Element, most: number, amount: number, -- how many of the chosen offer
	text: Element, button: any,
	answer: string, -- for an offer of others; its own ones are cancelled
	cancel: string,
}

local WIDTH, HEIGHT = 640, 436
local LEFT = 202 -- where the offers begin
local ROOM = WIDTH - LEFT
local TOP = 66 -- of the first table
local VIEWS = { { id = "offers", text = "Offers" }, { id = "details", text = "Details" }, { id = "mine", text = "My Offers" }, { id = "history", text = "History" } }

-- 1,234,567
local function withCommas(number: number): string
	local text = string.format("%.0f", number)
	local first = (#text - 1) % 3 + 1
	return string.sub(text, 1, first) .. string.gsub(string.sub(text, first + 1), "%d%d%d", ",%0")
end

local function show(element: Element, isShown: boolean)
	element:setStyle("display", if isShown then "block" else "none")
end

local function open(question: any): any
	local values = question.values
	local view: string = values.view
	local ware: number = if values.ware then values.ware.id else 0
	local wares: { Ware } = {}
	local shownWares = "" -- as the list has them
	local answered: { [string]: any } = {} -- what the button that was pressed is about

	local dialog = corelib.dialog({
		title = values.title, width = WIDTH, height = HEIGHT, class = "game-market",
		buttons = { { id = "close", text = "Close", key = "Escape" } },
		onButton = question.answer,
	})
	local function answer(button: string, its: { [string]: any })
		answered = its
		dialog.title:setClass("problem", false)
		dialog:setTitle(question.values.title)
		question.answer(button)
		answered = {}
	end

	local refresh: () -> ()
	local onChange: (name: string) -> ()
	local form = corelib.form(dialog.content, function(name: string)
		onChange(name)
	end)

	-- ---- The wares ----

	form:dropdown({ name = "category", x = 0, y = 0, width = 190, choices = values.categories, chosen = values.category })
	form:text({ x = 0, y = 26, width = 42, text = "Search:" })
	form:field({ name = "search", x = 44, y = 23, width = 146, most = 30, text = values.search })
	form:check({ name = "ofLevel", x = 0, y = 47, width = 62, text = "Level", tooltip = "Restrict list to objects that match your level", isOn = values.ofLevel })
	form:check({ name = "ofVocation", x = 64, y = 47, width = 60, text = "Voc.", tooltip = "Restrict list to objects that match your vocation", isOn = values.ofVocation })
	form:check({ name = "inDepot", x = 126, y = 47, width = 64, text = "Depot", tooltip = "Restrict list to objects that are in your depot", isOn = values.inDepot })
	local list = form:list({ name = "wares", x = 0, y = 73, width = 190, height = HEIGHT - 73, rows = {} })

	-- ---- Above the offers ----

	local tabs: { [string]: any } = {}
	for index, its in VIEWS do
		tabs[its.id] = form:button({ x = LEFT + (index - 1) * 90, y = 0, class = "large", id = its.id, text = its.text, onClick = function()
			view = its.id
			refresh()
			question.note()
		end })
	end
	local slot = ui.create("div", dialog.content)
	slot:setClass("slot", true)
	slot:setStyle("left", `{LEFT}px`)
	slot:setStyle("top", "26px")
	local picture = ui.create("item", slot)
	local name = form:text({ x = LEFT + 42, y = 28, width = 200, text = "" })
	local owned = form:text({ x = LEFT + 42, y = 44, width = 200, text = "" })
	local balance = form:text({ x = LEFT + 230, y = 28, width = ROOM - 230, text = "", class = "right" })
	local active = form:text({ x = LEFT + 230, y = 44, width = ROOM - 230, text = "", class = "right" })

	-- ---- The offers ----

	-- Never beyond its end: it would go there by itself, and tell so as if the player had moved it.
	local function setBar(side: Side, amount: number, most: number)
		side.amount = amount
		if amount <= side.most then
			side.bar:setAttribute("value", amount)
			side.bar:setAttribute("max", most)
		else
			side.bar:setAttribute("max", most)
			side.bar:setAttribute("value", amount)
		end
		side.most = most
	end
	local function showAmount(side: Side)
		local offer = side.offers[side.chosen]
		side.text.text = if offer and view == "offers" then `{side.amount} pieces for {withCommas(side.amount * offer.price)} gold` else ""
		side.button.setUsable(offer ~= nil)
	end
	local function choose(side: Side, key: string)
		side.chosen = key
		side.data.chosen = key
		setBar(side, 1, if side.offers[key] then side.offers[key].amount else 1)
		showAmount(side)
	end
	local function addSide(title: string, answerIt: string, cancelIt: string): Side
		local its: Side
		local data = ui.data({ rows = {}, chosen = "", first = "", last = "" })
		local element = ui.load("offers.rml", { parent = dialog.content, data = data, actions = {
			choose = function(key: string)
				choose(its, key)
			end,
		} })
		element:setStyle("left", `{LEFT}px`)
		element:setStyle("width", `{ROOM}px`)
		its = {
			data = data, element = element, offers = {}, chosen = "", most = 1, amount = 1, answer = answerIt, cancel = cancelIt,
			title = form:text({ x = LEFT, y = 0, width = ROOM, text = title }),
			bar = form:slider({ name = answerIt, x = LEFT, y = 0, width = 150, least = 1, most = 1, now = 1 }),
			text = form:text({ x = LEFT + 160, y = 0, width = 220, text = "" }),
			button = form:button({ x = WIDTH - 43, y = 0, text = "Accept", onClick = function()
				local offer = its.offers[its.chosen]
				if offer then
					answer(if view == "mine" then its.cancel else its.answer, { ends = tostring(offer.ends), counter = offer.counter, amount = its.amount })
				end
			end }),
		}
		return its
	end
	local sell, buy = addSide("Sell Offers:", "buy", "cancel-sell"), addSide("Buy Offers:", "sell", "cancel-buy")

	local function setOffers(side: Side, offers: { Offer })
		local rows = {}
		side.offers = {}
		for index, offer in offers do
			local key = `{offer.ends}/{offer.counter}`
			side.offers[key] = offer
			rows[index] = {
				key = key, name = offer.name, amount = withCommas(offer.amount), price = withCommas(offer.price), total = withCommas(offer.price * offer.amount),
				last = if view == "history" then offer.state else (offer :: any)["until"],
			}
		end
		side.data.rows = rows
		side.data.first = if view ~= "offers" then "Object" elseif side == sell then "Seller" else "Buyer"
		side.data.last = if view == "history" then "State" else "Ends"
		local offer = side.offers[side.chosen]
		if offer == nil then
			choose(side, "")
		else
			setBar(side, math.min(side.amount, offer.amount), offer.amount)
			showAmount(side)
		end
	end
	-- top: of its title. Its own offers have more room, and no amount to choose.
	local function place(side: Side, top: number, height: number, isShown: boolean)
		local hasAmount, hasButton = isShown and view == "offers", isShown and view ~= "history"
		side.title:setStyle("top", `{top}px`)
		side.element:setStyle("top", `{top + 14}px`)
		side.element:setStyle("height", `{height}px`)
		side.bar:setStyle("top", `{top + 14 + height + 5}px`)
		side.text:setStyle("top", `{top + 14 + height + 4}px`)
		side.button.element:setStyle("top", `{top + 14 + height + 2}px`)
		side.button.setText(if view == "mine" then "Cancel" else "Accept")
		show(side.title, isShown)
		show(side.element, isShown)
		show(side.bar, hasAmount)
		show(side.text, hasAmount)
		show(side.button.element, hasButton)
	end

	-- ---- What is known of it ----

	local details = form:field({ x = LEFT, y = TOP, width = ROOM, height = HEIGHT - TOP, isLong = true, isReadOnly = true })

	-- ---- A new offer ----

	local own = ui.create("div", dialog.content)
	own:setStyle("position", "absolute")
	own:setStyle("left", `{LEFT}px`)
	own:setStyle("top", "384px")
	own:setStyle("width", `{ROOM}px`)
	own:setStyle("height", "52px")
	local fee: Element
	local ownForm: any
	local function sums(): (number, number)
		local its = ownForm:values()
		return tonumber(its.amount) or 0, tonumber(its.price) or 0
	end
	local function showFee()
		local amount, price = sums()
		local total = amount * price
		fee.text = if total > 0 then `Total: {withCommas(total)} gold\nFee: {math.clamp(math.ceil(total / 100), 20, 1000)} gold` else ""
	end
	ownForm = corelib.form(own, showFee)
	ownForm:line({ x = 0, y = 0, width = ROOM })
	ownForm:choice("side", 1, {
		{ x = 0, y = 5, width = 54, text = "Sell", tooltip = "Create offer to sell objects" },
		{ x = 0, y = 30, width = 54, text = "Buy", tooltip = "Create offer to buy objects" },
	})
	ownForm:text({ x = 64, y = 9, width = 70, text = "Piece Price:" })
	ownForm:field({ name = "price", x = 134, y = 6, width = 76, most = 9 })
	ownForm:text({ x = 64, y = 34, width = 70, text = "Amount:" })
	ownForm:field({ name = "amount", x = 134, y = 31, width = 76, most = 5, text = "1" })
	fee = ownForm:text({ x = 220, y = 7, width = 160, height = 28, text = "\n" })
	ownForm:check({ name = "isAnonymous", x = 296, y = 30, width = 90, text = "Anonym.", tooltip = "Create anonymous offer" })
	local create = ownForm:button({ x = ROOM - 43, y = 31, id = "create", text = "Create", onClick = function()
		local amount, price = sums()
		local its = ownForm:values()
		answer("create", { sells = its.side == 1, amount = amount, price = price, isAnonymous = its.isAnonymous })
	end })

	-- ---- All of it ----

	local function setWares(now: { Ware })
		local rows: { any }, keys, chosen = {}, {}, 0
		for index, its in now do
			rows[index] = if its.owned > 0 then { text = `{its.name} ({its.owned})`, class = "owned" } else its.name
			keys[index] = `{its.id}:{its.owned}`
			if its.id == ware then
				chosen = index
			end
		end
		wares = now
		local all = table.concat(keys, " ")
		if all ~= shownWares then
			shownWares = all
			list.select(0)
			list.setRows(rows)
			list.select(chosen)
		end
	end

	function refresh()
		local now = question.values
		local its = now.ware
		for id, tab in tabs do
			tab.setPressed(id == view)
		end
		picture:setAttribute("number", if its then its.picture else 0)
		show(picture, its ~= nil)
		name.text = if its then its.name else "Please select an object."
		owned.text = if its then `In your depot: {its.owned}` else ""
		balance.text = `Balance: {withCommas(now.balance)} gold`
		active.text = `Your active offers: {now.activeOffers}`
		local isOwn = view == "mine" or view == "history"
		local height = if view == "offers" then 118 elseif view == "mine" then 146 else 168
		place(sell, TOP, height, view ~= "details")
		place(buy, if view == "offers" then TOP + 158 elseif view == "mine" then TOP + 186 else TOP + 188, height, view ~= "details")
		show(own, view == "offers")
		create.setUsable(its ~= nil)
		show(details.element, view == "details")
		show(slot, not isOwn)
		show(name, not isOwn)
		show(owned, not isOwn)
		-- Those of another view are still on their way to be changed.
		local isSame = now.view == view
		setOffers(sell, if isSame then now.sell else {})
		setOffers(buy, if isSame then now.buy else {})
		details.set(if its == nil then "" else now.details or "Loading...")
	end

	function onChange(changed: string)
		if changed == "wares" then
			local its = wares[list.selected()]
			if its == nil then
				return
			end
			ware = its.id
			if view ~= "details" then
				view = "offers"
			end
			choose(sell, "")
			choose(buy, "")
		elseif changed == "buy" or changed == "sell" then
			local side = if changed == "buy" then sell else buy
			side.amount = form:values()[changed]
			showAmount(side)
			return
		end
		question.note()
	end

	setWares(values.wares)
	refresh()
	return {
		dialog = dialog,
		update = function(now: any)
			question.values = now
			setWares(now.wares)
			refresh()
		end,
		values = function(isAnswer: boolean)
			if isAnswer then
				return answered
			end
			local its = form:values()
			return { view = view, ware = ware, category = its.category, search = its.search, ofLevel = its.ofLevel, ofVocation = its.ofVocation, inDepot = its.inDepot }
		end,
	}
end

local ask = corelib.asks({ market = open })
dialogs.claim("market", function(asked)
	ask(asked)
end)
