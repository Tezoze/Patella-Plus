--!strict
-- The text as far as it fits into so many pixels in the element's font, the last three letters of that as dots; and all of it for
-- a tooltip, or "" where it fits.
return function(element: Element, text: string, width: number): (string, string)
	if element:textWidth(text) <= width then
		return text, ""
	end
	local length = utf8.len(text) or 0
	repeat
		length -= 1
	until length <= 3 or element:textWidth(string.sub(text, 1, utf8.offset(text, length + 1) :: number - 1)) <= width
	return string.sub(text, 1, utf8.offset(text, math.max(length - 3, 0) + 1) :: number - 1) .. "...", text
end
