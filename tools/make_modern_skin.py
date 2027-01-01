"""Draw the pictures of the skin "Modern" (skins/modern) and write its skin.json.

Usage: python3 -I tools/make_modern_skin.py <folder with NotoSans-Regular.ttf and NotoSans-Medium.ttf> <skins/modern>

Only for who changes how it looks: the pictures are in the repository, and no build runs this. Needs Pillow. All is drawn
from scratch, nothing is taken from the client's pictures. The letters are those of Noto Sans (packaging/licenses).
Each picture is drawn eight times as large and made smaller, so that its edges are smooth.
"""

import json
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFont

SCALE = 8
CLEAR = (0, 0, 0, 0)
PANEL, PANEL_LIGHT = "#0f1d26", "#152833"
LINE, EDGE = "#24414e", "#2f5262"
FIELD = "#081117"
ACCENT, WHITE, ICON, DIM = "#3fd0d8", "#ffffff", "#b4ccd6", "#54707d"
RED, GOLD, GREEN, BLUE = "#ef6a6f", "#f0c14b", "#62d98a", "#5b97f2"

images, looks = {}, {}


def rgba(color, alpha=255):
	return tuple(int(color[at:at + 2], 16) for at in (1, 3, 5)) + (alpha,)


def mix(one, other, share):
	return tuple(round(a + (b - a) * share) for a, b in zip(rgba(one), rgba(other)))


class Canvas:
	"""Draws in the picture's own pixels, fractions too."""

	def __init__(self, width, height):
		self.size = (width, height)
		self.image = Image.new("RGBA", (width * SCALE, height * SCALE), CLEAR)

	def paint(self, mask, fill):
		"""fill: a colour, or two for from the top to the bottom."""
		if isinstance(fill, tuple) and isinstance(fill[0], str):
			over = Image.new("RGBA", self.image.size)
			pen = ImageDraw.Draw(over)
			for y in range(over.height):
				pen.line((0, y, over.width, y), fill=mix(fill[0], fill[1], y / (over.height - 1)))
		else:
			over = Image.new("RGBA", self.image.size, rgba(fill) if isinstance(fill, str) else fill)
		over.putalpha(ImageChops.multiply(over.getchannel("A"), mask))
		self.image.alpha_composite(over)

	def mask(self, draw):
		mask = Image.new("L", self.image.size, 0)
		draw(ImageDraw.Draw(mask))
		return mask

	def box(self, left, top, right, bottom, fill, radius=0, corners=(True, True, True, True)):
		area = [round(left * SCALE), round(top * SCALE), round(right * SCALE) - 1, round(bottom * SCALE) - 1]
		self.paint(self.mask(lambda pen: pen.rounded_rectangle(area, radius * SCALE, 255, corners=corners)), fill)

	def framed(self, left, top, right, bottom, edge, fill, radius=0, corners=(True, True, True, True)):
		self.box(left, top, right, bottom, edge, radius, corners)
		self.box(left + 1, top + 1, right - 1, bottom - 1, fill, max(radius - 1, 0), corners)

	def line(self, points, fill, width=1.5):
		points = [(x * SCALE, y * SCALE) for x, y in points]
		half = width * SCALE / 2

		def draw(pen):
			pen.line(points, 255, round(width * SCALE), "curve")
			for x, y in (points[0], points[-1]):
				pen.ellipse((x - half, y - half, x + half, y + half), 255)
		self.paint(self.mask(draw), fill)

	def shape(self, points, fill):
		self.paint(self.mask(lambda pen: pen.polygon([(x * SCALE, y * SCALE) for x, y in points], 255)), fill)

	def disc(self, x, y, radius, fill):
		self.paint(self.mask(lambda pen: pen.ellipse([(x - radius) * SCALE, (y - radius) * SCALE, (x + radius) * SCALE - 1, (y + radius) * SCALE - 1], 255)), fill)

	def ring(self, x, y, radius, fill, width=1.5, first=0, last=360):
		self.paint(self.mask(lambda pen: pen.arc([(x - radius) * SCALE, (y - radius) * SCALE, (x + radius) * SCALE, (y + radius) * SCALE], first, last, 255, round(width * SCALE))), fill)

	def cut(self, x, y, radius):
		hole = self.mask(lambda pen: pen.ellipse([(x - radius) * SCALE, (y - radius) * SCALE, (x + radius) * SCALE, (y + radius) * SCALE], 255))
		self.image.putalpha(ImageChops.subtract(self.image.getchannel("A"), hole))

	def finished(self):
		return self.image.convert("RGBa").resize(self.size, Image.Resampling.BOX).convert("RGBA")


def keep(name, states, border=None, hover=None):
	"""states: from the top, each a Canvas."""
	rows = [state.finished() for state in states + ([hover] if hover else [])]
	whole = Image.new("RGBA", (rows[0].width, sum(row.height for row in rows)), CLEAR)
	y = 0
	for row in rows:
		whole.paste(row, (0, y))
		y += row.height
	images[name] = whole
	look = {}
	if border:
		look["border"] = list(border)
	if hover:
		look["hover"] = True
	if look:
		looks[name] = look


def one(name, width, height, draw, border=None):
	canvas = Canvas(width, height)
	draw(canvas)
	keep(name, [canvas], border)


# ---- Frames ----

def frames():
	one("ui/background", 96, 96, lambda c: c.box(0, 0, 96, 96, PANEL))

	def titled(name, height, title):
		def draw(c):
			c.framed(0, 0, 104, height, EDGE, PANEL, 4)
			head = Canvas(104, title)  # its colours go from its top to its bottom
			head.box(1, 1, 103, title - 1, ("#21404f", "#14272f"), 3, (True, True, False, False))
			head.box(1, title - 1, 103, title, LINE)
			head.box(4, 1, 100, 2, rgba(ACCENT, 130))
			c.image.alpha_composite(head.image)
		one(name, 104, height, draw, (title, 4, 4, 4))
	titled("ui/window", 117, 17)
	titled("ui/frame", 115, 15)

	one("ui/panel", 43, 43, lambda c: c.framed(0, 0, 43, 43, LINE, PANEL, 4), (5, 5, 5, 5))
	one("ui/border", 100, 100, lambda c: c.framed(0, 0, 100, 100, LINE, PANEL), (2, 2, 2, 2))
	one("ui/console", 100, 116, lambda c: c.framed(0, 0, 100, 116, LINE, PANEL, 4), (4, 4, 4, 4))
	one("ui/console-text", 102, 102, lambda c: c.framed(0, 0, 102, 102, LINE, FIELD, 3), (3, 3, 3, 3))
	one("ui/splitter", 96, 5, lambda c: (c.box(0, 0, 96, 5, PANEL), c.box(0, 2, 96, 3, LINE)))
	one("ui/line", 96, 2, lambda c: c.box(0, 0, 96, 1, LINE))
	one("ui/line-vertical", 2, 96, lambda c: c.box(0, 0, 1, 96, LINE))
	one("ui/menu", 102, 102, lambda c: c.framed(0, 0, 102, 102, EDGE, "#11222c", 3), (3, 3, 3, 3))
	one("ui/field", 98, 98, lambda c: c.framed(0, 0, 98, 98, LINE, FIELD, 3), (3, 3, 3, 3))
	one("ui/field-shut", 98, 98, lambda c: c.framed(0, 0, 98, 98, "#1c323d", "#0d1920", 3), (3, 3, 3, 3))
	one("ui/list", 98, 98, lambda c: c.framed(0, 0, 98, 98, LINE, FIELD, 3), (3, 3, 3, 3))
	one("ui/check-frame", 98, 98, lambda c: c.framed(0, 0, 98, 98, "#1d3440", "#12222b", 3), (3, 3, 3, 3))
	one("ui/box", 34, 21, lambda c: c.framed(0, 0, 34, 21, LINE, FIELD, 3))
	one("ui/drop-area", 32, 42, lambda c: c.framed(0, 0, 32, 42, LINE, FIELD, 3))
	one("ui/states", 108, 13, lambda c: c.framed(0, 0, 108, 13, LINE, FIELD, 3), (3, 3, 3, 3))
	one("ui/states-edge", 1, 13, lambda c: c.box(0, 0, 1, 13, LINE))
	one("ui/resizer", 13, 13, lambda c: [c.line([(3 + at, 10), (10, 3 + at)], DIM, 1) for at in (0, 3)])

	def slot(edge, light):
		c = Canvas(34, 34)
		c.framed(0, 0, 34, 34, edge, (light, "#0a151c"), 3)
		return c
	keep("ui/slot", [slot("#2b4a58", "#1b303c")], None, slot(ACCENT, "#21414e"))
	keep("ui/slot-body", [slot("#2b4a58", "#1b303c")], None, slot(ACCENT, "#21414e"))
	one("ui/slot-highlight", 32, 32, lambda c: c.framed(0, 0, 32, 32, "#ffa000", rgba("#ffa000", 60), 3))

	def bar(name, light, dark):
		one(name, 90, 14, lambda c: (c.box(0, 0, 90, 14, "#060d12", 4), c.box(1, 1, 89, 13, (light, dark), 3)), (0, 5, 0, 5))
	bar("ui/bar-back", "#0b161d", "#13232c")
	bar("ui/bar-health", "#ee5f66", "#98202a")
	bar("ui/bar-mana", "#5b9af5", "#1f4ea8")
	one("ui/progress", 90, 11, lambda c: c.framed(0, 0, 90, 11, LINE, FIELD, 3), (3, 3, 3, 3))
	one("ui/progress-filled", 90, 11, lambda c: (c.framed(0, 0, 90, 11, LINE, FIELD, 3), c.box(1, 1, 89, 10, ("#4fdfe6", "#1f8d96"), 2)), (3, 3, 3, 3))

	def ring(c):
		c.box(0, 0, 108, 108, PANEL)
		c.disc(54, 54, 53.5, "#060d12")
		c.ring(54, 54, 53, EDGE, 2)
		c.cut(54, 54, 50)
		c.ring(54, 54, 51, ACCENT, 1.25)
	one("ui/minimap-ring", 108, 108, ring)

	def compass(c):
		c.disc(21.5, 21.5, 21, EDGE)
		c.disc(21.5, 21.5, 20, ("#1d3947", "#0e1c24"))
		c.disc(21.5, 21.5, 6, FIELD)
		c.disc(21.5, 21.5, 3, ACCENT)
		for x, y in ((0, -1), (0, 1), (-1, 0), (1, 0)):
			at = lambda far, side: (21.5 + x * far + y * side, 21.5 + y * far + x * side)
			c.shape([at(17.5, 0), at(11.5, 4), at(11.5, -4)], ACCENT if y == -1 else ICON)
	one("ui/compass", 43, 43, compass)


# ---- Buttons ----

UP, OVER, DOWN = (EDGE, ("#1f3b49", "#152935")), (ACCENT, ("#285060", "#1a3441")), (ACCENT, ("#0b171e", "#10222b"))


def plate(width, height, look, radius=3):
	c = Canvas(width, height)
	c.framed(0, 0, width, height, look[0], look[1], radius)
	return c


def button(name, width, height, border=None, radius=3):
	keep(name, [plate(width, height, UP, radius), plate(width, height, DOWN, radius)], border, plate(width, height, OVER, radius))


def icon_button(name, size, draw, down=ACCENT, more=()):
	"""draw(canvas, colour) draws in a square of 20."""
	def state(look, color):
		c = plate(size, size, look, 3)
		icon = Canvas(20, 20)
		draw(icon, color)
		c.image.alpha_composite(icon.image.resize((size * SCALE, size * SCALE), Image.Resampling.LANCZOS))
		return c
	keep(name, [state(UP, ICON), state(DOWN, down), *(state(UP, color) for color in more)], None, state(OVER, WHITE))


def buttons():
	button("ui/button", 43, 20, (3, 3, 3, 3))
	button("ui/small-button", 34, 20, (3, 3, 3, 3))
	button("ui/medium-button", 58, 20, (3, 3, 3, 3))
	button("ui/large-button", 86, 20, (3, 3, 3, 3))
	button("ui/icon-button", 16, 16, (3, 3, 3, 3))

	def color(look):
		c = Canvas(12, 12)
		c.box(0, 0, 12, 12, look, 2)
		c.image.putalpha(ImageChops.subtract(c.image.getchannel("A"), c.mask(lambda pen: pen.rectangle([SCALE, SCALE, 11 * SCALE - 1, 11 * SCALE - 1], 255))))
		return c
	keep("ui/color-button", [color("#060d12"), color(WHITE)])

	def check(is_on):
		c = Canvas(12, 12)
		if is_on:
			c.box(0, 0, 12, 12, ACCENT, 3)
			c.line([(3, 6.2), (5.2, 8.4), (9, 3.8)], "#06222a", 1.7)
		else:
			c.framed(0, 0, 12, 12, "#3a6070", FIELD, 3)
		return c
	keep("ui/check", [check(False), check(True)])

	def arrow(x, y):
		"""A chevron that points there."""
		def draw(c, color):
			at = lambda far, side: (10 + x * far + y * side, 10 + y * far + x * side)
			c.line([at(-2.5, -5), at(3, 0), at(-2.5, 5)], color, 2.4)
		return draw
	for name, x, y in (("up", 0, -1), ("down", 0, 1), ("left", -1, 0), ("right", 1, 0)):
		icon_button("ui/scroll-" + name, 12, arrow(x, y))
	one("ui/scroll-back", 12, 96, lambda c: c.box(0, 0, 12, 96, "#0b161d"))
	one("ui/scroll-back-wide", 96, 12, lambda c: c.box(0, 0, 96, 12, "#0b161d"))

	def thumb(width, height, edge, fill):
		c = Canvas(width, height)
		c.framed(1, 1, width - 1, height - 1, edge, fill, 4)
		return c
	keep("ui/scroll-bar", [thumb(12, 44, EDGE, "#244755")], (6, 0, 6, 0), thumb(12, 44, ACCENT, "#2f5c6d"))
	keep("ui/scroll-bar-wide", [thumb(44, 12, EDGE, "#244755")], (0, 6, 0, 6), thumb(44, 12, ACCENT, "#2f5c6d"))

	def tab(edge, fill, accent):
		c = Canvas(96, 18)
		c.framed(0, 0, 95, 22, edge, fill, 4)
		if accent:
			c.box(3, 0, 92, 2, accent, 1)
		return c
	keep("ui/tab", [tab("#1d3440", "#0e1b23", None), tab(EDGE, "#1a3542", ACCENT)], (4, 5, 1, 4), tab(EDGE, "#142731", None))

	def side(x, color):
		c = Canvas(18, 18)
		c.framed(1, 1, 17, 17, EDGE, "#142731", 3)
		c.line([(9 - 2 * x, 5), (9 + 2 * x, 9), (9 - 2 * x, 13)], color, 2)
		return c
	for name, x in (("left", -1), ("right", 1)):
		keep("ui/tabs-" + name, [side(x, color) for color in (ICON, ACCENT, RED, WHITE)], None, side(x, ACCENT))


# ---- What is on the buttons ----

def person(c, color, legs, arms):
	c.disc(10, 4.4, 2, color)
	c.line([(10, 7.6), (10, 11.6)], color, 3)
	for limb in legs + arms:
		c.line(limb, color, 1.8)


def shield(c, color, fill=None):
	points = [(4.5, 4.5), (10, 3), (15.5, 4.5), (15.5, 10), (13.8, 13.8), (10, 16.8), (6.2, 13.8), (4.5, 10)]
	if fill:
		c.shape(points, fill)
	c.line(points + points[:1], color, 1.6)


def sword(c, color, flip=False):
	at = lambda x, y: (20 - x if flip else x, y)
	c.line([at(15.5, 4.5), at(7.5, 12.5)], color, 2)
	c.line([at(5.2, 10.2), at(9.8, 14.8)], color, 1.7)
	c.line([at(7, 13), at(4.5, 15.5)], color, 1.7)


def cross(c, color):
	c.line([(6, 6), (14, 14)], color, 2.2)
	c.line([(14, 6), (6, 14)], color, 2.2)


def glass(c, color, is_in):
	c.ring(8.7, 8.7, 5.2, color, 1.7)
	c.line([(12.6, 12.6), (16, 16)], color, 2.4)
	c.line([(6.4, 8.7), (11, 8.7)], color, 1.6)
	if is_in:
		c.line([(8.7, 6.4), (8.7, 11)], color, 1.6)


def floors(c, color, way):
	c.shape([(10, 10 + way * 7), (15.5, 10 + way * 1), (4.5, 10 + way * 1)], color)
	c.line([(10, 10 + way * 1), (10, 10 - way * 5.5)], color, 3)


def speaker(c, color, waves):
	c.shape([(3.5, 7.8), (6.3, 7.8), (10, 4.2), (10, 15.8), (6.3, 12.2), (3.5, 12.2)], color)
	for wave in range(waves):
		c.ring(9.4, 10, 4 + 3 * wave, color, 1.6, -45, 45)


def forbidden(c, color):
	c.ring(10, 10, 6.4, color, 2)
	c.line([(5.8, 5.8), (14.2, 14.2)], color, 2)


def question(c, color):
	c.ring(10, 7.6, 3.4, color, 2, 180, 60 + 360)
	c.line([(11.4, 10.2), (10, 11.2), (10, 12.6)], color, 2)
	c.disc(10, 15.6, 1.3, color)


def lines(c, color):
	for y in (5.5, 10, 14.5):
		c.disc(5, y, 1.2, color)
		c.line([(8.2, y), (15.5, y)], color, 1.9)


def hand(c, color):
	for x, top in ((6.6, 7), (9, 4.8), (11.4, 4.8), (13.8, 6.4)):
		c.line([(x, top), (x, 11.5)], color, 1.8)
	c.shape([(5.7, 10), (14.7, 10), (14.4, 14), (12.6, 16.6), (8.4, 16.6)], color)
	c.line([(6.8, 14), (4.2, 11.4)], color, 1.9)


def folder(c, color, is_new):
	points = [(4, 5.5), (8.4, 5.5), (9.8, 7.4), (16, 7.4), (16, 15), (4, 15), (4, 5.5)]
	c.line(points, color, 1.6)
	if is_new:
		c.line([(10, 9.2), (10, 13.2)], color, 1.6)
		c.line([(8, 11.2), (12, 11.2)], color, 1.6)


def envelope(c, color):
	c.line([(3.8, 5.6), (16.2, 5.6), (16.2, 14.6), (3.8, 14.6), (3.8, 5.6)], color, 1.6)
	c.line([(4.4, 6.4), (10, 10.8), (15.6, 6.4)], color, 1.6)


def double(c, color, x):
	for at in (-3, 2.4):
		c.line([(10 + at * x - 1.6 * x, 5), (10 + at * x + 2.4 * x, 10), (10 + at * x - 1.6 * x, 15)], color, 2)


def icons():
	icon_button("buttons/offensive", 20, lambda c, color: (sword(c, color), sword(c, color, True)), RED)
	icon_button("buttons/balanced", 20, lambda c, color: (shield(c, color), c.line([(13.5, 6.5), (8, 12)], color, 1.8), c.line([(6.8, 10.4), (9.8, 13.4)], color, 1.5)), GOLD)
	icon_button("buttons/defensive", 20, lambda c, color: shield(c, color, mix(color, PANEL, .5)), GREEN)
	icon_button("buttons/stand", 20, lambda c, color: person(c, color, [[(9.2, 11.6), (8.4, 16.6)], [(10.8, 11.6), (11.6, 16.6)]], [[(8.8, 7.6), (6.8, 11.4)], [(11.2, 7.6), (13.2, 11.4)]]))
	icon_button("buttons/chase", 20, lambda c, color: person(c, color, [[(9.8, 11.4), (7.6, 13.6), (4.4, 14.2)], [(10.4, 11.4), (13, 13.4), (12.4, 16.8)]], [[(9.4, 7.6), (6.6, 8.4), (5.8, 11)], [(10.6, 7.8), (13, 10), (15.6, 9)]]))
	icon_button("buttons/secure", 20, hand, RED)
	icon_button("buttons/options", 20, lines)
	icon_button("buttons/help", 20, question)
	icon_button("buttons/zoom-in", 20, lambda c, color: glass(c, color, True))
	icon_button("buttons/zoom-out", 20, lambda c, color: glass(c, color, False))
	icon_button("buttons/floor-up", 20, lambda c, color: floors(c, color, -1))
	icon_button("buttons/floor-down", 20, lambda c, color: floors(c, color, 1))
	icon_button("buttons/outfit-previous", 20, lambda c, color: double(c, color, -1))
	icon_button("buttons/outfit-next", 20, lambda c, color: double(c, color, 1))
	icon_button("buttons/close", 12, cross, RED)
	icon_button("buttons/minimize", 12, lambda c, color: c.line([(5.4, 10), (14.6, 10)], color, 2.4))
	icon_button("buttons/restore", 12, lambda c, color: (c.line([(5, 10), (15, 10)], color, 2.4), c.line([(10, 5), (10, 15)], color, 2.4)))
	icon_button("buttons/up", 12, lambda c, color: (c.line([(5.4, 9), (10, 4.4), (14.6, 9)], color, 2.2), c.line([(10, 5), (10, 15.4)], color, 2.2)))
	icon_button("buttons/channel-new", 16, lambda c, color: folder(c, color, True))
	icon_button("buttons/channel-close", 16, cross, RED)
	icon_button("buttons/server-messages", 16, envelope)
	icon_button("buttons/say", 16, lambda c, color: speaker(c, color, 1))
	icon_button("buttons/whisper", 16, lambda c, color: speaker(c, color, 0))
	icon_button("buttons/yell", 16, lambda c, color: speaker(c, color, 2))
	icon_button("buttons/ignore", 16, forbidden, ACCENT, (RED,))

	def small(name, draw, height=12):
		"""Without a plate; draw as for icon_button."""
		icon = Canvas(20, 20)
		draw(icon)
		c = Canvas(12, height)
		c.image.alpha_composite(icon.image.resize((12 * SCALE, 12 * SCALE), Image.Resampling.LANCZOS).crop((0, 0, 12 * SCALE, height * SCALE)))
		keep(name, [c])

	def heart(c):
		c.disc(6.4, 7, 4, RED)
		c.disc(13.6, 7, 4, RED)
		c.shape([(2.8, 8.6), (17.2, 8.6), (10, 17.4)], RED)
		c.disc(6, 6, 1.4, "#ffc3c5")

	def drop(c):
		c.disc(10, 11.4, 5.6, BLUE)
		c.shape([(10, 1), (15.2, 9.4), (4.8, 9.4)], BLUE)
		c.disc(8, 12, 1.5, "#c6dcff")
	small("icons/health", heart, 11)
	small("icons/mana", drop, 11)
	small("icons/skills", lambda c: [c.box(x, top, x + 3.6, 17, color, 1) for x, top, color in ((3, 10, ICON), (8.2, 6, ACCENT), (13.4, 3, ICON))])
	small("icons/battle", lambda c: (sword(c, RED), sword(c, ICON, True)))
	small("icons/vip", lambda c: (c.disc(10, 6.2, 3.6, GOLD), c.box(3.6, 11, 16.4, 21, GOLD, 5)))
	small("icons/trade", lambda c: (c.line([(4, 7), (15, 7)], GREEN, 2.2), c.shape([(12.6, 2.6), (17.6, 7), (12.6, 11.4)], GREEN), c.line([(16, 14), (6, 14)], GOLD, 2.2), c.shape([(7.4, 9.6), (2.4, 14), (7.4, 18.4)], GOLD)))
	small("icons/mod", lambda c: question(c, ACCENT))


# ---- 10.98's: the buttons that are pictures, the PvP modes and the Store ----

def letters_of(folder, c, text, x, baseline, color, size=9):
	font = ImageFont.truetype(os.path.join(folder, "NotoSans-Medium.ttf"), size * SCALE)
	c.paint(c.mask(lambda pen: pen.text((x * SCALE, baseline * SCALE), text, 255, font, "ls")), color)


def skull(c, color, x=10, y=9, size=1, hole="#13232c"):
	c.disc(x, y, 5.4 * size, color)
	c.box(x - 3 * size, y + 3 * size, x + 3 * size, y + 7.4 * size, color, 1)
	for way in (-1, 1):
		c.disc(x + way * 2.2 * size, y + 0.4 * size, 1.5 * size, hole)
	c.box(x - 0.5 * size, y + 5 * size, x + 0.5 * size, y + 7.4 * size, hole)


def coin(c, x, y):
	"""The Store's coin."""
	c.disc(x, y, 4.2, "#8a6420")
	c.disc(x, y, 3.4, GOLD)
	c.box(x - 1.6, y - 1.8, x + 1.6, y - 0.8, "#8a6420")
	c.box(x - 0.5, y - 1.8, x + 0.5, y + 2.2, "#8a6420")


def pictures_1098(folder):
	def bars(c, color):
		for y in (4.6, 9, 13.4):
			c.framed(3.6, y - 1.2, 16.4, y + 2.2, color, rgba(color, 90), 1)
	icon_button("buttons/skills", 20, bars)
	icon_button("buttons/battle", 20, lambda c, color: (sword(c, color), sword(c, color, True)))
	icon_button("buttons/vip", 20, lambda c, color: (c.disc(10, 6.6, 3, color), c.box(4.6, 11, 15.4, 16.6, color, 3)))
	icon_button("buttons/quests", 20, lambda c, color: (c.line([(10, 5.6), (4, 4.4), (4, 14.4), (10, 15.8), (16, 14.4), (16, 4.4), (10, 5.6)], color, 1.6), c.line([(10, 5.6), (10, 15.8)], color, 1.4)))
	icon_button("buttons/kills", 20, skull, RED)
	icon_button("buttons/row-options", 20, lines)
	icon_button("buttons/leave", 20, lambda c, color: (c.line([(11, 4), (15.6, 4), (15.6, 16), (11, 16)], color, 1.7), c.line([(4, 10), (11, 10)], color, 1.8), c.line([(8.4, 7), (11.4, 10), (8.4, 13)], color, 1.8)), RED)
	icon_button("buttons/expert", 20, lambda c, color: c.line([(13.4, 5.4), (7.4, 5.4), (7.4, 10), (12.4, 10), (7.4, 10), (7.4, 14.6), (13.4, 14.6)], color, 1.9), GOLD, ("#35505c",))

	def small_hand(c, color):
		icon = Canvas(20, 20)
		hand(icon, color)
		c.image.alpha_composite(icon.image.resize((14 * SCALE, 14 * SCALE), Image.Resampling.LANCZOS), (1 * SCALE, 5 * SCALE))
	icon_button("buttons/dove", 20, lambda c, color: (small_hand(c, color), c.shape([(12, 4), (17, 4), (17, 8), (14.5, 10.6), (12, 8)], color)), GREEN)
	icon_button("buttons/white-hand", 20, lambda c, color: (small_hand(c, color), c.line([(12, 4), (17, 4), (17, 8), (14.5, 10.4), (12, 8), (12, 4)], color, 1.2)), WHITE)
	icon_button("buttons/yellow-hand", 20, lambda c, color: (small_hand(c, color), c.line([(17, 3.6), (12.4, 8.2)], color, 1.6), c.line([(12, 6), (14.6, 8.6)], color, 1.3)), GOLD)
	icon_button("buttons/red-fist", 20, lambda c, color: (small_hand(c, color), skull(c, color, 14.6, 5.6, 0.52)), RED)

	def wide(look, color):
		c = plate(43, 20, look)
		letters_of(folder, c, "PvP", 5, 13.4, color)
		icon = Canvas(20, 20)
		hand(icon, color)
		c.image.alpha_composite(icon.image, (22 * SCALE, 0))
		return c
	keep("buttons/secure-wide", [wide(UP, ICON), wide(DOWN, RED)], None, wide(OVER, WHITE))
	button("buttons/stop", 42, 13)

	def shop(name, width, height, text):
		def state(look, color):
			c = plate(width, height, look)
			coin(c, 9, height / 2)
			letters_of(folder, c, text, 17, height / 2 + 3.2, color)
			return c
		keep("buttons/" + name, [state(UP, ICON), state(DOWN, GOLD)], None, state(OVER, WHITE))
	shop("store", 64, 13, "Store")
	shop("experience-boost", 66, 14, "XP Boost")

	def purse(look, color):
		c = plate(42, 13, look)
		c.framed(14, 3, 28, 11, color, "#13232c", 2)
		c.line([(14.6, 6), (27.4, 6)], color, 1)
		c.disc(21, 6.6, 1.5, GOLD)
		return c
	keep("buttons/store-inbox", [purse(UP, ICON), purse(DOWN, GOLD)], None, purse(OVER, WHITE))

	def kills():
		c = Canvas(12, 12)
		skull(c, RED, 6, 4.8, 0.85, PANEL)
		return c
	keep("icons/kills", [kills()])
	one("icons/blessing", 12, 12, lambda c: (c.box(5, 1, 7, 11, GOLD, 1), c.box(2.4, 3.4, 9.6, 5.4, GOLD, 1)))
	one("ui/slot-blessed", 32, 32, lambda c: [c.box(*edge, GOLD) for edge in ((0, 0, 32, 1), (0, 31, 32, 32), (0, 1, 1, 31), (31, 1, 32, 31))])
	for name, light, dark in (("many", GREEN, "#2f8a4e"), ("few", GOLD, "#a37a1c"), ("last", RED, "#98202a")):
		one("ui/kills-" + name, 69, 3, lambda c, light=light, dark=dark: c.box(0, 0, 69, 3, (light, dark)))
	for name, color in (("low", GREEN), ("medium", GOLD), ("heavy", RED)):
		one("icons/lag-" + name, 15, 15, lambda c, color=color: (c.disc(7.5, 7.5, 6.6, "#060d12"), c.disc(7.5, 7.5, 5.4, color)))


# ---- What an empty slot shows ----

def slots():
	color = "#2c4a58"

	def slot(name, draw):
		one("slots/" + name, 32, 32, draw)
	slot("head", lambda c: (c.box(8, 6, 24, 22, color, 8), c.box(8, 14, 24, 26, color, 2), c.box(11, 15, 21, 17.4, FIELD, 1), c.box(15, 15, 17, 26, FIELD)))
	slot("neck", lambda c: (c.ring(16, 11, 8, color, 2, 0, 180), c.line([(8, 11), (9, 6)], color, 2), c.line([(24, 11), (23, 6)], color, 2), c.disc(16, 22.4, 3.6, color)))
	slot("back", lambda c: (c.ring(16, 8, 4, color, 2, 180, 360), c.box(8, 8, 24, 26, color, 4), c.box(8, 15, 24, 16.4, FIELD), c.box(11, 18, 21, 23, FIELD, 1), c.box(14.6, 13.4, 17.4, 18, "#3a5f70", 1)))
	slot("body", lambda c: c.shape([(11, 6), (13.4, 8), (18.6, 8), (21, 6), (27, 10), (24.6, 15), (22, 13.8), (22, 26), (10, 26), (10, 13.8), (7.4, 15), (5, 10)], color))
	slot("right", lambda c: (c.shape([(8, 8), (16, 5.6), (24, 8), (24, 16), (21.4, 21.6), (16, 26.4), (10.6, 21.6), (8, 16)], color), c.line([(16, 9), (16, 22)], FIELD, 1.4), c.line([(11, 14), (21, 14)], FIELD, 1.4)))
	slot("left", lambda c: (c.line([(24, 7), (13, 18)], color, 3), c.line([(9.6, 15), (16.8, 22.2)], color, 2.4), c.line([(12, 20), (8, 24)], color, 2.8)))
	slot("legs", lambda c: c.shape([(9, 6), (23, 6), (24, 26), (18, 26), (16, 13), (14, 26), (8, 26)], color))
	slot("feet", lambda c: (c.shape([(8, 7), (14, 7), (14, 18), (15, 24), (5, 24), (5, 20.6), (8, 19)], color), c.shape([(18, 7), (24, 7), (24, 19), (27, 20.6), (27, 24), (17, 24), (18, 18)], color)))
	slot("finger", lambda c: (c.ring(16, 18.4, 6.6, color, 2.6), c.shape([(16, 12.4), (12.4, 8.6), (14.2, 6), (17.8, 6), (19.6, 8.6)], "#3a5f70")))
	slot("ammo", lambda c: (c.line([(8, 24), (22, 10)], color, 2.2), c.shape([(26, 6), (24, 14), (18, 8)], color), c.line([(8, 24), (8, 19)], color, 2), c.line([(8, 24), (13, 24)], color, 2)))


# ---- The letters ----

def fonts(folder):
	def font(name, file, size, cell, baseline, line, outline=0):
		letters = ImageFont.truetype(os.path.join(folder, file), size)
		low = ImageFont.truetype(os.path.join(folder, file), size - 2)  # a capital with an accent, which would be too high
		whole, widths = Image.new("RGBA", (32 * cell[0], 7 * cell[1]), CLEAR), []
		for index in range(224):
			text = bytes([index + 32]).decode("cp1252", "replace")
			if index + 32 == 127 or text == "\ufffd":
				text = "|"
			its = low if 0xC0 <= index + 32 <= 0xDD and index + 32 != 0xD7 else letters
			left = min(its.getbbox(text, anchor="ls")[0], 0)
			mask = Image.new("L", cell, 0)
			ImageDraw.Draw(mask).text((outline - left, baseline), text, 255, its, "ls")
			letter = Image.new("RGBA", cell, CLEAR)
			if outline:
				around = Image.new("L", cell, 0)
				for x in (-1, 0, 1):
					for y in (-1, 0, 1):
						around = ImageChops.lighter(around, ImageChops.offset(mask, x, y))
				letter.paste((0, 0, 0, 255), (0, 0), around)
			over = Image.new("RGBA", cell, (255, 255, 255, 255))
			over.putalpha(mask)
			letter.alpha_composite(over)
			whole.paste(letter, (index % 32 * cell[0], index // 32 * cell[1]))
			widths.append(min(max(round(its.getlength(text)), 1) + (1 if outline else 0), cell[0]))
		images["fonts/" + name] = whole
		looks["fonts/" + name] = {"line": line, "widths": widths}
	font("smooth", "NotoSans-Regular.ttf", 12, (16, 13), 10, 14)
	font("sharp", "NotoSans-Regular.ttf", 12, (16, 13), 10, 14)
	font("small", "NotoSans-Medium.ttf", 9, (12, 10), 7, 10)
	font("bordered", "NotoSans-Medium.ttf", 11, (18, 14), 10, 15, 1)


def main():
	if len(sys.argv) != 3:
		sys.exit("usage: make_modern_skin.py <folder of the font> <skins/modern>")
	frames()
	buttons()
	icons()
	pictures_1098(sys.argv[1])
	slots()
	fonts(sys.argv[1])
	for name, image in images.items():
		path = os.path.join(sys.argv[2], "images", *name.split("/")) + ".png"
		os.makedirs(os.path.dirname(path), exist_ok=True)
		image.save(path, optimize=True)
	about = {"id": "modern", "name": "Modern", "version": "1.0", "author": "Patella-Plus", "api": 1, "layout": "modern"}
	text = ["\t%s: %s" % (json.dumps(key), json.dumps(value)) for key, value in about.items()]
	text.append('\t"images": {\n' + ",\n".join("\t\t%s: %s" % (json.dumps(name), json.dumps(looks[name])) for name in sorted(looks)) + "\n\t}")
	with open(os.path.join(sys.argv[2], "skin.json"), "w", encoding="ascii", newline="\n") as file:
		file.write("{\n" + ",\n".join(text) + "\n}\n")


if __name__ == "__main__":
	main()
