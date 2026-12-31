--!strict
-- The skins, a page of the options: a line for each, and below them what is known of the chosen one.

local corelib = modules.require("corelib")

type Skin = { name: string, about: string, problem: string }
export type Part = { onKey: (key: string) -> (), values: () -> any, fill: (kept: any) -> () }

return function(parent: Element, values: any, width: number, note: () -> (), make: () -> ()): Part
	local skins: { Skin } = values.skins
	local list: any
	local about: Element
	local function show()
		local its = skins[list.selected()]
		local isBad = its ~= nil and its.problem ~= ""
		local text = if its == nil then "" elseif isBad then its.problem else its.about
		about.text = text
		about:setAttribute("tooltip", text)
		about:setClass("wrong", isBad)
	end
	local form = corelib.form(parent, function()
		show()
		note()
	end)
	local rows = {}
	for index, its in skins do
		rows[index] = { text = its.name, class = if its.problem == "" then "client-skin" else "client-skin-wrong" }
	end
	list = form:list({ name = "skin", x = 0, y = 0, width = width, height = 104, rows = rows, selected = values.chosen })
	about = form:text({ x = 0, y = 112, width = width, height = 42, text = "\n", class = "client-skin-about" })
	form:button({ x = 0, y = 196, class = "large", id = "make-skin", text = "Make a Skin", tooltip = "Writes the client's pictures into a new skin, a file for each. Change them there, then press Apply.", onClick = make })
	form:text({ x = 0, y = 160, width = width, text = "Skins are folders in:" })
	local folder = form:text({ x = 0, y = 174, width = width, text = values.folder, class = "client-option-name" })
	folder:setAttribute("tooltip", values.folder)
	show()
	return {
		onKey = function(key: string)
			if key == "Up" then
				list.move(-1)
			elseif key == "Down" then
				list.move(1)
			end
		end,
		values = function()
			return form:values()
		end,
		fill = function(kept: any)
			form:fill(kept)
			show()
		end,
	}
end
