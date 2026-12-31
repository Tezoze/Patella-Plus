--!strict
-- The row of the panel with your hit points and mana, as the client's own one showed them. The page is status.rml.

local interface: any = modules.require("game_interface")

local NAME = "status" -- the client's for this row
local HEIGHT = 32
local isWide = client.layout == "modern" -- status.rcss
local BAR = if isWide then 158 else 90 -- the width of a full bar

local data = ui.data({ isWide = isWide, health = 0, mana = 0, healthWidth = 0, manaWidth = 0 })

local function widthOf(value: number, most: number): number
	return if value >= most then BAR else math.max(BAR * value // most, 0)
end

local function refresh()
	if game.isInside then
		data.health, data.healthWidth = player.health, widthOf(player.health, player.maxHealth)
		data.mana, data.manaWidth = player.mana, widthOf(player.mana, player.maxMana)
	end
end

local row: { setHeight: (height: number) -> (), remove: () -> () }? = nil -- while the game is open

-- Another screen may have no place for it.
if interface.addPanelRow then
	client.claim(NAME, function(isOpen)
		if row then
			row.remove()
			row = nil
		end
		if isOpen then
			refresh()
			local element = ui.load("status.rml", { parent = interface.panelRows, data = data })
			row = interface.addPanelRow({ name = NAME, element = element, height = HEIGHT })
		end
	end)
	player.onHealth(refresh)
	player.onMana(refresh)
	game.onEnter(refresh)
else
	print("this screen has no place for the status bars: it gives no addPanelRow")
end

return {}
