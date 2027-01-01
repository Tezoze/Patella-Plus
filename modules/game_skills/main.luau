--!strict
-- The Skills window: what the client's own one showed, to the pixel. The page is skills.rml; here is what stands in its lines, and
-- the menu of the right mouse button.

local corelib = modules.require("corelib")
local interface = modules.require("game_interface")

local NAME = "skills" -- the client's for this window
local MARGIN = 10 -- around the lines
local LINE, BAR = 14, 9 -- the height of a line, and what a bar adds to it: 10 where it is drawn, but the client counts 9
local SCROLL_BAR = 12
local TRAINING_FULL = 12 * 60 -- minutes
local LEAST = 38 -- the height of a scroll bar

local hasDetails = game.has("details") -- 10.98's lines
local hasStamina, hasExperienceBar = game.has("stamina"), game.has("experienceBar")
local STAMINA_FULL = if hasExperienceBar then 42 * 60 else 56 * 60 -- minutes

type Line = {
	name: string,
	value: () -> string,
	option: string?, -- whether it has a bar
	percent: (() -> number)?,
	tooltip: (() -> string)?, -- of the bar; without one it says what is still to go
	color: string?,
	least: (() -> number)?, -- the value without spells and equipment: another one has another colour
	number: (() -> number)?, -- that is compared with it
	isBoost: (() -> boolean)?, -- whether the separator is the button for more experience
}

-- ---- What the lines say ----

-- 1,234,567
local function withCommas(number: number): string
	local text = string.format("%d", number)
	local first = (#text - 1) % 3 + 1
	return string.sub(text, 1, first) .. string.gsub(string.sub(text, first + 1), "%d%d%d", ",%0")
end

local function levelPercent(): number
	return player.levelPercent
end

-- The client's whole numbers are rounded towards 0.
local function quotient(number: number, by: number): number
	return (number - math.fmod(number, by)) / by
end

local function experienceTooltip(): string
	local level = player.level
	local next = level + 1
	local needed = if next >= 1 and next <= 500 then (((level - 5) * next + 17) * next - 12) // 6 * 100 else 0x7fffffff
	local rest, perHour = needed - player.experience, player.experiencePerHour
	local unit = if hasDetails then "XP" else "exp."
	local text = `{rest} {unit} for next level`
	if perHour == 0 then
		return text
	end
	local minutes = if perHour < 1 then 0 else quotient(rest * 60, perHour)
	return `{text}, currently {perHour} {unit} per hour, next level in {quotient(minutes, 60)} hours and {math.fmod(minutes, 60) + 0} minutes` -- + 0: no "-0"
end

local function staminaTooltip(): string
	local minutes = player.stamina
	local text = `You have {minutes // 60} hours and {minutes % 60} minutes left`
	if not hasExperienceBar then
		return text
	elseif minutes < 1 then
		return "You have no stamina left and receive no more experience and no loot"
	elseif minutes < 841 then
		return text .. " and receive 50% less experience and no loot"
	elseif minutes > 2400 then
		return text .. " and receive 50% more experience (premium only)"
	end
	return text
end

local function staminaPercent(): number
	return math.min(player.stamina * 100 // STAMINA_FULL, 100)
end

local function hoursOf(minutes: number): string
	return string.format("%d:%02d", minutes // 60, minutes % 60)
end

local RED, GREEN, ORANGE, YELLOW = "#c00000", "#00c000", "#c06000", "#c0c000"

local lines: { Line } = {}
local events: { [Line]: string } = {} -- what it shows, by the name of the event that tells a change

local function add(event: string, line: Line)
	table.insert(lines, line)
	events[line] = event
end

local function amount(name: string): () -> string
	return function()
		return withCommas((player :: any)[name])
	end
end

local level: Line = { name = "Level", value = amount("level"), option = "levelBar", percent = levelPercent, color = RED }
if hasDetails then
	add("level", level)
end
add("experience", {
	name = "Experience", value = amount("experience"), color = RED,
	option = if hasExperienceBar then "experienceBar" else nil, percent = levelPercent, tooltip = experienceTooltip,
})
if hasDetails then
	add("details", {
		name = "XP Gain Rate",
		value = function()
			return `{player.details().experienceRate}%`
		end,
		tooltip = function()
			return `Your current XP gain rate amounts to {player.details().experienceRate}%.`
		end,
	})
	add("details", {
		name = "", value = function() return "" end,
		isBoost = function() return player.details().canBoost end,
	})
else
	add("level", level)
end
add("health", { name = if game.has("soul") then "Hit Points" else "Hitpoints", value = amount("health") })
add("mana", { name = "Mana", value = amount("mana") })
if game.has("soul") then
	add("soul", { name = "Soul Points", value = amount("soul") })
end
add("capacity", { name = "Capacity", value = amount("capacity") })
if hasDetails then
	add("details", {
		name = "Speed",
		value = function()
			return withCommas(player.details().speed)
		end,
		number = function() return player.details().speed end,
		least = function() return player.details().baseSpeed end,
	})
	add("details", {
		name = "Food",
		value = function()
			return hoursOf(player.details().food // 60)
		end,
		tooltip = function()
			local food = player.details().food
			return if food == 0 then "You are hungry\nIf you eat something you will regenerate Hit Points and Mana over time."
				else `You are satiated for {food // 60} minutes and {food % 60} seconds`
		end,
	})
end
if hasStamina then
	add("stamina", {
		name = "Stamina", option = "staminaBar", percent = staminaPercent, tooltip = staminaTooltip, color = ORANGE,
		value = function()
			return hoursOf(player.stamina)
		end,
	})
end
if hasDetails then
	add("details", {
		name = "Offline Training", option = "offlineTrainingBar", color = ORANGE,
		value = function()
			return hoursOf(player.details().offlineTraining)
		end,
		percent = function()
			return math.min(player.details().offlineTraining * 100 // TRAINING_FULL, 100)
		end,
		tooltip = function()
			local minutes = player.details().offlineTraining
			return `You have {minutes // 60} hours and {minutes % 60} minutes of offline training time left`
		end,
	})
end
add("magicLevel", {
	name = "Magic Level", value = amount("magicLevel"), option = "magicLevelBar", color = RED,
	percent = function()
		return player.magicLevelPercent
	end,
	number = function() return player.magicLevel end,
	least = if hasDetails then function() return player.details().baseMagicLevel end else nil,
})
add("", { name = "", value = function() return "" end }) -- the separator

local SKILLS = { fist = "Fist Fighting", club = "Club Fighting", sword = "Sword Fighting", axe = "Axe Fighting", distance = "Distance Fighting", shielding = "Shielding", fishing = "Fishing" }
local ORDER = { "fist", "club", "sword", "axe", "distance", "shielding", "fishing" }
for _, skill in ORDER do
	add(skill, {
		name = SKILLS[skill], option = skill .. "Bar", color = GREEN,
		value = function()
			return withCommas(player.skill(skill).level)
		end,
		percent = function()
			return player.skill(skill).percent
		end,
		number = function() return player.skill(skill).level end,
		least = function() return player.skill(skill).base end,
	})
end

if hasDetails then
	add("", { name = "", value = function() return "" end })
	local function addPair(names: { string }, chance: string, amount_: string, text: string)
		for index, field in { chance, amount_ } do
			add("details", {
				name = names[index],
				value = function()
					return `{(player.details() :: any)[field]}%`
				end,
				tooltip = function()
					local details: any = player.details()
					return string.format(text, details[chance], details[amount_])
				end,
			})
		end
	end
	addPair({ "Critical Chance", "Critical Damage" }, "criticalChance", "criticalDamage", "You have a %d%% chance to cause %d%% additional damage")
	addPair({ "Life Leech Chance", "Life Leech" }, "lifeLeechChance", "lifeLeech", "You have a %d%% chance to get %d%% of the damage as health gain")
	addPair({ "Mana Leech Chance", "Mana Leech" }, "manaLeechChance", "manaLeech", "You have a %d%% chance to get %d%% of the damage as mana gain")
end

-- ---- The page ----

type Shown = { name: string, value: string, tooltip: string, isSeparator: boolean, hasBar: boolean, length: number, color: string, change: string, isBoost: boolean }

local data = ui.data({ lines = {}, height = 0 })
local shown: { Shown } = {} -- as the page has it
local textWidth = 136

local function hasBar(line: Line): boolean
	return line.option ~= nil and options.get(line.option)
end

-- Outside of the game nothing is known. A window that is open when the game ends keeps its last numbers, as the client's did behind
-- the box that says why; the next one has none before the game has told them.
local isKnown = game.isInside
local window: any = nil

local function whatOf(line: Line): Shown
	local isWithBar = hasBar(line)
	local isSeparator = line.name == ""
	local value = if isKnown then line.value() elseif line.name == "Stamina" or line.name == "Food" or line.name == "Offline Training" then "0:00" elseif isSeparator then "" else "0"
	local percent = if isKnown and isWithBar and line.percent then line.percent() else 0
	local tooltip = ""
	if isKnown and (isWithBar or hasDetails and line.tooltip and not line.option) then
		tooltip = if line.tooltip then line.tooltip() else `You have {100 - percent} percent to go`
	end
	-- What spells and equipment make of it.
	local change = ""
	if isKnown and line.least and line.number then
		local now, least = line.number(), line.least()
		if now ~= least then
			change = if now > least then "better" else "worse"
			local sum = `{withCommas(now)} = {withCommas(least)} {if now > least then "+" else "-"} {withCommas(math.abs(now - least))}`
			tooltip = if tooltip == "" then sum else `{sum}\n{tooltip}`
		end
	end
	return {
		name = line.name, value = value, tooltip = tooltip, isSeparator = isSeparator, hasBar = isWithBar,
		length = (textWidth - 2) * percent // 100,
		color = if line.name == "Stamina" and percent < 25 then YELLOW else line.color or RED,
		change = change, isBoost = isKnown and line.isBoost ~= nil and line.isBoost(),
	}
end

local function isSame(one: any, other: any): boolean
	for name, value in one do
		if other == nil or other[name] ~= value then
			return false
		end
	end
	return true
end

-- The lines that event changes, or all. In a fight there are many a second: the page is only touched where a text is another.
local function refresh(event: string?)
	if window and not isKnown then
		return
	end
	local isChanged = false
	for index, line in lines do
		if event == nil or events[line] == event then
			local now = whatOf(line)
			if not isSame(now, shown[index]) then
				shown[index], isChanged = now, true
			end
		end
	end
	if isChanged then
		data.lines = shown
	end
end

-- ---- The window ----

local timer: Connection? = nil

local function contentHeight(): number
	local result = 2 * MARGIN
	for _, line in lines do
		result += if hasBar(line) then LINE + BAR else LINE
	end
	return result
end

-- With fewer bars it stays as high as it is, until something changes its height: then it is no higher than its lines.
local function limit()
	local most = contentHeight()
	if data.height ~= most then
		data.height = most
		window:setLimits(LEAST, most, true)
	end
end

-- For all at once: also those without a line in this version, for the player may start another one.
local ALL = { "experienceBar", "staminaBar", "offlineTrainingBar", "levelBar", "magicLevelBar" }
for _, skill in ORDER do
	table.insert(ALL, skill .. "Bar")
end

local function openMenu()
	local entries: { any } = {}
	local function addToggle(option: string, name: string)
		if not options.isForced(option) then
			table.insert(entries, { if options.get(option) then "Hide " .. name else "Show " .. name, function()
				options.set(option, not options.get(option))
			end })
		end
	end
	if hasExperienceBar and not options.isForced("experienceBar") then
		table.insert(entries, { "Reset Experience Counter", player.resetExperiencePerHour })
		addToggle("experienceBar", "Experience")
	end
	addToggle("levelBar", "Level")
	addToggle("magicLevelBar", "Magic Level")
	local isAllForced = options.isForced("levelBar") and options.isForced("magicLevelBar")
	for _, skill in ORDER do
		addToggle(skill .. "Bar", SKILLS[skill])
		isAllForced = isAllForced and options.isForced(skill .. "Bar")
	end
	if isAllForced then
		return
	end
	if hasStamina then
		addToggle("staminaBar", "Stamina")
	end
	if hasDetails then
		addToggle("offlineTrainingBar", "Offline Training")
	end
	local function setAll(value: boolean): () -> ()
		return function()
			for _, option in ALL do
				if not options.isForced(option) then
					options.set(option, value)
				end
			end
		end
	end
	table.insert(entries, "-")
	table.insert(entries, { "Show all Skill Bars", setAll(true) })
	table.insert(entries, { "Hide all Skill Bars", setAll(false) })
	ui.menu(entries)
end

local function open(place: Place?)
	if window or not pcall(client.setOpen, NAME, true) then
		return -- the game is over already
	end
	refresh()
	local most = contentHeight()
	data.height = most
	window = corelib.window({
		id = NAME, title = "Skills", icon = "icon-skills",
		file = "skills.rml", data = data, actions = { boost = function() client.run("store") end },
		height = if place and place.height then place.height else most, minHeight = LEAST, maxHeight = most,
		canFloat = options.get("floatingWindows"),
	})
	local page = window.content:find("skills") :: Element
	page:on("rightclick", openMenu)
	page:on("resize", function()
		local box = page:box()
		if box and box.width > 0 then
			textWidth = box.width - SCROLL_BAR - 2 * MARGIN
			refresh()
		end
	end)
	window:onClose(function()
		window = nil
		if timer then
			timer:stop()
			timer = nil
		end
		client.setOpen(NAME, false)
	end)
	if hasExperienceBar then
		timer = timers.every(1000, function()
			refresh("experience")
		end)
	end
	(interface.showWindow or corelib.showAlone)(window, place)
end

client.claim(NAME, function(isOpen, place)
	if isOpen then
		open(place)
	elseif window then
		window:close()
	end
end)

-- ---- What changes ----

local function on(event: string): () -> ()
	return function()
		if window then
			refresh(event)
		end
	end
end

local function onLevel()
	if window then
		refresh("level")
		refresh("experience") -- its bar and its tooltip
	end
end
player.onLevel(onLevel)
player.onExperience(on("experience"))
player.onHealth(on("health"))
player.onMana(on("mana"))
player.onMagicLevel(on("magicLevel"))
player.onCapacity(on("capacity"))
if game.has("soul") then
	player.onSoul(on("soul"))
end
if hasStamina then
	player.onStamina(on("stamina"))
end
if hasDetails then
	player.onDetails(function()
		on("details")()
		on("magicLevel")()
	end)
end
player.onSkill(function(name)
	on(name)()
end)

game.onEnter(function()
	isKnown = true
	if window then
		refresh()
		limit()
	end
end)
game.onLeave(function()
	isKnown = false
end)

options.onChange(function()
	if window and isKnown then
		refresh()
		limit()
	end
end)

return {}
