--!strict
-- The quest log, and the missions of one quest. Both may be open before the server has said what is in them.

local corelib = modules.require("corelib")

type Quest = { id: number, text: string }
type Mission = { name: string, description: string }

local function byArrows(list: () -> any): (key: string) -> ()
	return function(key: string)
		if key == "Up" then
			list().move(-1)
		elseif key == "Down" then
			list().move(1)
		end
	end
end

local kinds: { [string]: (question: any) -> any } = {
	quests = function(question)
		local quests: { Quest } = {}
		local chosen = question.values.chosen
		local list: any
		local dialog = corelib.dialog({
			title = question.values.title, width = 300, height = 268,
			buttons = { { id = "show", text = "Show", key = "Return" }, { id = "close", text = "Close", key = "Escape" } },
			onButton = question.answer,
			onKey = byArrows(function()
				return list
			end),
		})
		local form = corelib.form(dialog.content, function()
			local quest = quests[list.selected()]
			if quest then
				chosen = quest.id
				question.note()
			end
		end)
		list = form:list({ name = "list", x = 0, y = 0, width = 300, height = 268, rows = {} })
		local function update(values: any)
			quests = values.quests
			local rows, index = {}, 0
			for number, quest in quests do
				rows[number] = quest.text
				if quest.id == chosen then
					index = number
				end
			end
			list.setRows(rows)
			list.select(index)
		end
		update(question.values)
		return {
			dialog = dialog, update = update,
			values = function()
				return { chosen = chosen }
			end,
			fill = function(kept: any)
				chosen = kept.chosen
				update(question.values)
			end,
		}
	end,

	quest = function(question)
		local missions: { Mission } = {}
		local list: any
		local dialog = corelib.dialog({
			title = question.values.title, width = 300, height = 258, buttons = { { id = "close", text = "Close", key = "Return" } },
			onButton = question.answer,
			onKey = function(key: string)
				if key == "Escape" then
					question.answer("close")
				elseif key == "Up" or key == "Down" then
					list.move(if key == "Up" then -1 else 1)
				end
			end,
		})
		local description: any
		local function show()
			local mission = missions[list.selected()]
			description.set(if mission then mission.description else "")
		end
		local form = corelib.form(dialog.content, show)
		form:text({ x = 0, y = 0, width = 300, text = question.values.name })
		list = form:list({ name = "list", x = 0, y = 18, width = 300, height = 118, rows = {} })
		description = form:field({ x = 0, y = 140, width = 300, height = 118, isLong = true, isReadOnly = true })
		local function update(values: any)
			missions = values.missions
			local rows = {}
			for index, mission in missions do
				rows[index] = mission.name
			end
			list.select(0)
			list.setRows(rows)
			show()
		end
		update(question.values)
		return { dialog = dialog, update = update }
	end,
}

local show = corelib.asks(kinds)
for name in kinds do
	dialogs.claim(name, function(asked)
		show(asked)
	end)
end
