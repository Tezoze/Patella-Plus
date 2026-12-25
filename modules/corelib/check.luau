--!strict
-- What the other modules give is looked at when they give it: a mistake is told with the line that has made it, and not when a
-- window needs the thing. Each gives back what was right.

local MODULE = 3 -- for error: who has called the function of corelib that asks here

local function shown(value: any): string
	return if type(value) == "table" or type(value) == "function" then type(value) else tostring(value)
end

local function text(value: any, name: string): string
	if type(value) ~= "string" then
		error(`{name} must be a string, not {shown(value)}`, MODULE)
	end
	return value
end

local function isFinite(value: any): boolean
	return type(value) == "number" and value == value and math.abs(value) ~= math.huge
end

-- Pixels, or a place: a whole number comes back.
local function number(value: any, name: string): number
	if not isFinite(value) then
		error(`{name} must be a finite number, not {shown(value)}`, MODULE)
	end
	return math.floor(value)
end

local function icon(value: any): string | number
	if type(value) ~= "string" and not isFinite(value) then
		error(`icon must be a skin's name or an item's number, not {shown(value)}`, MODULE)
	end
	return value
end

local function options(value: any): any
	if type(value) ~= "table" then
		error(`options must be a table, not {shown(value)}`, MODULE)
	end
	return value
end

-- modules.call will run it, as the module's in whose file it stands. The client's own functions stand in none.
local function handler(value: any, name: string): any
	if type(value) ~= "function" then
		error(`{name} must be a function, not {shown(value)}`, MODULE)
	elseif debug.info(value :: (...any) -> ...any, "s") == "[C]" then
		error(`{name} must be a function of your own file: give it one that calls the client's`, MODULE)
	end
	return value
end

return { text = text, number = number, icon = icon, options = options, handler = handler }
