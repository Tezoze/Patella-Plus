--!strict
-- The Store of 10.98, where things are bought with Tibia Coins, with the gift of coins and their history; and the list of what premium
-- gives. The pictures of the products are on a website, which the client does not ask: they have none. The buttons are in the panel.

local corelib = modules.require("corelib")
local buttons: any = modules.require("game_buttons")

type Category = { name: string, description: string, isBelow: boolean, state: number }
type Offer = { id: string, name: string, description: string, price: number, usualPrice: number, state: number, refusal: string, parts: { string } }
type Entry = { time: string, amount: number, description: string }

local WIDTH, HEIGHT = 600, 372
local PAGE = 336 -- the height of what is above the two lines at the bottom
local STATES = { " (new)", " (sale)", " (limited)" }

local function withCommas(number: number): string
	local text = string.format("%.0f", math.abs(number))
	local first = (#text - 1) % 3 + 1
	return (if number < 0 then "-" else "") .. string.sub(text, 1, first) .. string.gsub(string.sub(text, first + 1), "%d%d%d", ",%0")
end

ui.load("store.rml"):remove() -- its styles stay

local function openStore(question: any): any
	local answered: { [string]: any } = {}
	local pages: { [string]: Element } = {}
	local page = "products"
	local answers: number = question.values.answers
	local asksName = false

	local onButton: (id: string) -> ()
	local dialog = corelib.dialog({
		title = question.values.title, width = WIDTH, height = HEIGHT, class = "game-store",
		buttons = { { id = "gift", text = "Gift" }, { id = "history", text = "History" }, { id = "close", text = "Close", key = "Escape" } },
		onButton = function(id: string)
			onButton(id)
		end,
	})
	local message: Element
	local function tell(text: string, isGood: boolean)
		message.text = text
		message:setClass("good", isGood)
		message:setClass("bad", not isGood)
	end
	local function answer(button: string, its: { [string]: any }?)
		answered = its or {}
		dialog.title:setClass("problem", false)
		dialog:setTitle(question.values.title)
		tell("", true)
		question.answer(button)
		answered = {}
	end
	local function addPage(name: string): Element
		local element = ui.load("store.rml", { parent = dialog.content })
		element:setStyle("width", `{WIDTH}px`)
		element:setStyle("height", `{PAGE}px`)
		pages[name] = element
		return element
	end
	local function show(name: string)
		page = name
		for its, element in pages do
			element:setStyle("display", if its == name then "block" else "none")
		end
		dialog:setButtonText("history", if name == "history" then "Back" else "History")
		dialog:setButtonText("gift", if name == "gift" then "Back" else "Gift")
	end

	-- ---- The products ----

	local categories: { Category } = {}
	local offers: { Offer } = {}
	local category, chosen = "", ""
	local shownCategories, shownOffers = "", ""
	local categoryList: any
	local offerList: any
	local showOffer: () -> ()
	local products = corelib.form(addPage("products"), function(name: string)
		if name == "categories" then
			local its = categories[categoryList.selected()]
			if its then
				category = its.name
			end
		else
			local its = offers[offerList.selected()]
			chosen = if its then its.id else ""
			showOffer()
		end
	end)
	products:text({ x = 0, y = 0, width = 150, text = "Categories:" })
	categoryList = products:list({ name = "categories", x = 0, y = 15, width = 150, height = PAGE - 15, rows = {} })
	products:text({ x = 158, y = 0, width = 200, text = "Products:" })
	offerList = products:list({ name = "offers", x = 158, y = 15, width = 212, height = PAGE - 15, rows = {} })
	products:text({ x = 378, y = 0, width = 220, text = "Details:" })
	local offerName = products:text({ x = 378, y = 17, width = 222, height = 28, text = "", class = "strong" })
	local offerText = products:field({ x = 378, y = 48, width = 222, height = 204, isLong = true, isReadOnly = true })
	local price = products:text({ x = 378, y = 258, width = 222, text = "" })
	local refusal = products:text({ x = 378, y = 274, width = 222, height = 42, text = "", class = "bad" })
	local buy = products:button({ x = 514, y = PAGE - 20, class = "large", id = "buy", text = "Buy", onClick = function()
		show("confirm")
	end })
	-- A choice in a list is no press yet: only the click that made it is one, and it comes with this.
	categoryList.element:on("click", function()
		if category ~= "" and category ~= question.values.category then
			answer("browse", { category = category })
		end
	end)

	local function current(): Offer?
		for _, offer in offers do
			if offer.id == chosen then
				return offer
			end
		end
		return nil
	end
	local function priceOf(offer: Offer): string
		return `Price: {withCommas(offer.price)} Coins` .. if offer.usualPrice > 0 then ` (usually {withCommas(offer.usualPrice)})` else ""
	end
	local confirmText: Element
	function showOffer()
		local offer = current()
		local text = if offer then offer.description else ""
		if offer and #offer.parts > 0 then
			text ..= "\n\nThis package contains:\n" .. table.concat(offer.parts, "\n")
		end
		offerName.text = if offer then offer.name else ""
		offerText.set(text)
		price.text = if offer then priceOf(offer) else ""
		refusal.text = if offer then offer.refusal else ""
		buy.setUsable(offer ~= nil and offer.refusal == "")
		confirmText.text = if offer then `Do you want to buy this product for this character?\n\n{offer.name}\n{priceOf(offer)}` else ""
		if offer == nil and page == "confirm" then
			show("products")
		end
	end

	-- ---- The question before a purchase, and for a new name ----

	local confirm = corelib.form(addPage("confirm"))
	confirm:text({ x = 150, y = 90, width = 300, text = "Confirmation of Purchase", class = "strong" })
	confirmText = confirm:text({ x = 150, y = 114, width = 300, height = 84, text = "\n" })
	confirm:button({ x = 274, y = 214, class = "large", id = "confirm", text = "Buy", onClick = function()
		show("products")
		answer("buy", { offer = chosen })
	end })
	confirm:button({ x = 364, y = 214, class = "large", id = "refuse", text = "Cancel", onClick = function()
		show("products")
	end })

	local naming = corelib.form(addPage("name"))
	naming:text({ x = 150, y = 90, width = 300, text = "Enter New Character Name", class = "strong" })
	naming:text({ x = 150, y = 114, width = 300, text = "Please enter the new name for your character:" })
	local newName = naming:field({ name = "name", x = 150, y = 134, width = 300, most = 29 })
	naming:button({ x = 274, y = 166, class = "large", id = "rename", text = "Ok", onClick = function()
		answer("name", { name = newName.get() })
	end })
	naming:button({ x = 364, y = 166, class = "large", id = "no-name", text = "Cancel", onClick = function()
		answer("no-name")
	end })

	-- ---- The gift ----

	local giftAmount: Element
	local giftMost = 1
	local gift: any
	gift = corelib.form(addPage("gift"), function()
		giftAmount.text = `Amount to gift: {withCommas(gift:values().amount)}`
	end)
	gift:text({ x = 150, y = 70, width = 300, height = 56, text = "Please select the amount of Tibia Coins\nyou like to gift and enter the name\nof the character that should receive the\nTibia Coins." })
	local giftHas = gift:text({ x = 150, y = 134, width = 300, text = "" })
	giftAmount = gift:text({ x = 150, y = 152, width = 300, text = "Amount to gift: 1" })
	local giftBar = gift:slider({ name = "amount", x = 150, y = 170, width = 300, least = 1, most = 1, now = 1 })
	gift:text({ x = 150, y = 193, width = 60, text = "Recipient:" })
	gift:field({ name = "name", x = 212, y = 190, width = 238, most = 29 })
	gift:button({ x = 364, y = 220, class = "large", id = "give", text = "Gift", onClick = function()
		local its = gift:values()
		answer("gift", { name = its.name, amount = its.amount })
	end })

	-- ---- The history ----

	local history = corelib.form(addPage("history"))
	history:text({ x = 0, y = 0, width = 400, text = "In this list you can see all of your Tibia Coins transactions." })
	local entries = history:list({ x = 0, y = 17, width = WIDTH, height = PAGE - 43, rows = {} })
	local pageText = history:text({ x = 250, y = PAGE - 17, width = 120, text = "" })
	local previous = history:button({ x = 0, y = PAGE - 20, class = "large", id = "previous", text = "Previous Page", onClick = function()
		answer("history", { page = question.values.page - 1 })
	end })
	local following = history:button({ x = WIDTH - 86, y = PAGE - 20, class = "large", id = "next", text = "Next Page", onClick = function()
		answer("history", { page = question.values.page + 1 })
	end })

	-- ---- Below them ----

	local bottom = corelib.form(dialog.content)
	message = bottom:text({ x = 0, y = HEIGHT - 32, width = WIDTH, text = "" })
	local coins = bottom:text({ x = 0, y = HEIGHT - 14, width = WIDTH, text = "", class = "strong" })

	function onButton(id: string)
		if id == "close" then
			question.answer("close")
		elseif page == id then
			show("products")
		elseif id == "history" then
			show("history")
			answer("history", { page = 0 })
		else
			show("gift")
		end
	end

	local function update(now: any)
		question.values = now
		categories, offers = now.categories, now.offers
		local rows: { any }, keys, index = {}, {}, 0
		for number, its in categories do
			local text = its.name .. (STATES[its.state] or "")
			rows[number] = if its.isBelow then { text = text, class = "below" } else text
			keys[number] = its.name
			if its.name == now.category then
				index = number
			end
		end
		local all = table.concat(keys, "\n")
		if all ~= shownCategories then
			shownCategories = all
			categoryList.setRows(rows)
		end
		if now.category ~= "" then
			category = now.category
			categoryList.select(index)
		end
		rows, keys, index = {}, {}, 0
		for number, its in offers do
			local text = its.name .. (STATES[its.state] or "")
			rows[number] = if its.refusal ~= "" then { text = text, class = "refused" } else text
			keys[number] = `{its.id} {its.refusal ~= ""}`
			if its.id == chosen then
				index = number
			end
		end
		all = table.concat(keys, "\n")
		if all ~= shownOffers then
			shownOffers = all
			if index == 0 and #offers > 0 then
				index, chosen = 1, offers[1].id
			end
			offerList.setRows(rows)
			offerList.select(index)
		end
		showOffer()

		local lines: { any } = {}
		for number, its: Entry in now.history do
			lines[number] = { text = `{its.time}   {if its.amount > 0 then "+" else ""}{withCommas(its.amount)}   {its.description}`, class = if its.amount > 0 then "gained" else "spent" }
		end
		entries.setRows(if not now.hasHistory then { "Loading..." } elseif #lines == 0 then { "There are no transactions yet." } else lines)
		pageText.text = if now.pages > 0 then `Page {now.page + 1} / {now.pages}` else ""
		previous.setUsable(now.page > 0)
		following.setUsable(now.page + 1 < now.pages)

		local most = math.max(now.transferable, 1)
		if most ~= giftMost then
			gift:fill({ amount = 1 })
			giftBar:setAttribute("max", most)
			giftMost = most
			giftAmount.text = "Amount to gift: 1"
		end
		giftHas.text = `Transferable Tibia Coins: {withCommas(now.transferable)}`
		coins.text = if not now.isOpen then "Loading..." else `Tibia Coins: {withCommas(now.coins)} (transferable: {withCommas(now.transferable)}){if now.isUpdating then " (updating)" else ""}`

		if (now.wantsName ~= "") ~= asksName then
			asksName = now.wantsName ~= ""
			show(if asksName then "name" else "products")
			if asksName then
				newName.set("")
				newName.focus()
			end
		end
		if now.answers ~= answers then
			answers = now.answers
			tell(now.message, not now.isProblem)
		end
	end
	show("products")
	update(question.values)
	return {
		dialog = dialog, update = update,
		values = function(): any
			return answered
		end,
	}
end

local function openPremium(question: any): any
	local values = question.values
	local rows = values.features
	local dialog = corelib.dialog({
		title = values.title, width = 300, height = 26 + #rows * 14,
		buttons = { { id = "store", text = "Store" }, { id = "close", text = "Close", key = "Escape" } },
		onButton = question.answer,
	})
	local form = corelib.form(dialog.content)
	form:text({ x = 0, y = 0, width = 300, text = `Account Status: {values.state}` })
	form:text({ x = 0, y = 22, width = 300, height = #rows * 14, text = table.concat(rows, "\n") })
	return { dialog = dialog }
end

local kinds = { store = openStore, premium = openPremium }
local ask = corelib.asks(kinds)
for name in kinds do
	dialogs.claim(name, function(asked)
		ask(asked)
	end)
end

if game.has("store") then
	buttons.add({ id = "store", text = "Store", tooltip = "Open the Store", onClick = function()
		client.run("store")
	end })
	buttons.add({ id = "store-inbox", text = "Inbox", tooltip = "Open the Store inbox", onClick = function()
		client.run("storeInbox")
	end })
	buttons.add({ id = "premium", text = "Prem.", tooltip = "Gain access to all Premium features", onClick = function()
		client.run("premium")
	end })
end
