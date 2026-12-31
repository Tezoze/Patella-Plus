--!strict
-- What the client asks, one question at a time: kinds has a function for each kind, which opens the dialog for it. The module that
-- claims those kinds hands on what it gets.

local check = require("check")

export type Asked = { number: number, kind: string, values: any, kept: any }
export type View = {
	dialog: any, -- of corelib.dialog
	form: any?, -- of corelib.form: its values are the answer's
	values: ((isAnswer: boolean) -> any)?, -- or these
	fill: ((kept: any) -> ())?, -- as values gave it once, in a dialog that is open again
	update: ((values: any) -> ())?, -- the client has news for the open dialog
}
export type Question = {
	values: any,
	answer: (button: string) -> (), -- with what values gives. A problem is shown, and the dialog stays
	note: () -> (), -- what is chosen so far: it is there again when the modules start again
}

return function(kinds: { [string]: (its: Question) -> View }): (asked: Asked?) -> ()
	for name, open in kinds do
		check.handler(open, name)
	end
	local shown: View? = nil
	local number = 0

	local function values(view: View?, isAnswer: boolean): any
		if view and view.values then
			return modules.call(view.values, isAnswer)
		end
		return if view and view.form then view.form:values() else nil
	end
	local function close()
		local view = shown
		shown = nil
		if view then
			view.dialog:close()
		end
	end

	return function(asked: Asked?)
		if asked == nil then
			close()
			return
		end
		local open = shown
		if open and asked.number == number then
			if open.update then
				open.update(asked.values)
			end
			return
		end
		close()
		number = asked.number
		local mine = number
		local view: View? = nil
		view = kinds[asked.kind]({
			values = asked.values,
			answer = function(button: string)
				local problem = dialogs.answer(mine, button, values(view, true))
				if problem and view and view == shown then
					view.dialog:setProblem(problem)
				end
			end,
			note = function()
				if view and view == shown then
					dialogs.note(mine, values(view, false))
				end
			end,
		})
		shown = view
		if view and asked.kept then
			local fill, form = view.fill, view.form
			-- Another version of the module may have kept them: what doesn't fit is left out.
			pcall(function()
				if fill then
					fill(asked.kept)
				elseif form then
					form:fill(asked.kept)
				end
			end)
		end
	end
end
