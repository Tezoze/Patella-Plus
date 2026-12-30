--!strict
-- What is seen before the game: the client's picture, and five buttons on a panel. The picture is a part of the client: a module that
-- takes the place of this one must have <part name="start"/>, too.

local start = ui.load("start.rml")

for _, button in { "enterGame", "account", "options", "info", "exit" } do
	(start:find(`start-{button}`) :: Element):on("click", function()
		client.start(button)
	end)
end
