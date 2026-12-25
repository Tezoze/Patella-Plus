--!strict
-- An edge that the mouse moves up and down: what is above it gets higher or lower.

export type Number = number | () -> number
export type Options = {
	get: () -> number, -- the height of what is above it
	set: (height: number) -> (), -- the mouse wants this one
	least: Number?,
	most: Number?,
}

-- The functions may be another module's: modules.call runs them as that one's.
local function valueOf(number: Number?, otherwise: number): number
	local value: any = number
	if type(value) == "function" then
		value = modules.call(value)
	end
	return if type(value) == "number" and value == value then value else otherwise
end

local function splitter(element: Element, options: Options)
	local grip = 0 -- from the height to the mouse

	element:setClass("corelib-splitter", true)
	element:on("mousedown", function(event)
		grip = event.y - valueOf(options.get, 0)
	end)
	element:on("drag", function(event)
		local least = valueOf(options.least, 0)
		local most = valueOf(options.most, math.huge)
		modules.call(options.set, math.max(math.min(event.y - grip, most), least))
	end)
end

return splitter
