--!strict
-- What a <minimap> shows: the place that the player looks at, or the one around them, and how near.

local STEP = 24 -- half pixels that a scroll goes, which are so many fields at the least zoom
local LAST, LOWEST = 65535, 15 -- of the world

-- What an earlier version or a hand has written there may be anything.
local function keptZoom(key: string, default: number): number
	local kept = storage.getShared(key)
	return if kept == 1 or kept == 2 or kept == 4 or kept == 8 then kept :: number else default
end

-- key: of the shared storage, for the zoom. default: the first one.
return function(key: string, default: number)
	local view = {
		zoom = keptZoom(key, default),
		at = nil :: { x: number, y: number, z: number }?, -- nil: around the player
	}
	local data = ui.data({ zoom = view.zoom, at = "" })
	view.data = data

	function view.look(x: number, y: number, z: number)
		local its = { x = math.clamp(x, 0, LAST), y = math.clamp(y, 0, LAST), z = math.clamp(z, 0, LOWEST) }
		view.at = its
		data.at = `{its.x},{its.y},{its.z}`
	end

	function view.centre()
		view.at = nil
		data.at = ""
	end

	function view.move(x: number, y: number, floors: number)
		if game.isInside then
			local from = view.at or player.position
			view.look(from.x + x, from.y + y, from.z + floors)
		end
	end

	function view.scroll(x: number, y: number)
		view.move(x * STEP // view.zoom, y * STEP // view.zoom, 0)
	end

	-- Whether it is another one now.
	function view.setZoom(now: number): boolean
		if now < 1 or now > 8 then
			return false
		end
		view.zoom = now
		data.zoom = now
		pcall(storage.setShared, key, now) -- there may be no room for it
		return true
	end

	function view.zoomIn()
		view.setZoom(view.zoom * 2)
	end

	function view.zoomOut()
		view.setZoom(view.zoom // 2)
	end

	function view.floor(floors: number)
		view.move(0, 0, floors)
	end

	return view
end
