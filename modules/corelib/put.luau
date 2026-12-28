--!strict
-- Gives an element its place inside its parent, in pixels. Without a height it isn't shown. A style sheet must say
-- "position: absolute" for it. What is as it was isn't set again: that would cost a layout.

local last: { [Element]: { [string]: string } } = setmetatable({}, { __mode = "k" }) :: any

local function put(element: Element, x: number, y: number, width: number, height: number)
	local before = last[element] or {}
	local styles = {
		display = if height > 0 then "block" else "none",
		left = `{x}px`,
		top = `{y}px`,
		width = `{math.max(width, 0)}px`,
		height = `{math.max(height, 0)}px`,
	}
	for name, value in styles do
		if before[name] ~= value then
			element:setStyle(name, value)
		end
	end
	last[element] = styles
end

return put
