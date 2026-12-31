"""Draws the start screen's picture of the skin "Modern": a castle at a lake by night. All of it is drawn here, from nothing.

  python3 -I tools/make_modern_background.py <UncialAntiqua-Regular.ttf> skins/modern

The font is of https://github.com/google/fonts (ofl/uncialantiqua, SIL Open Font License 1.1). Needs Pillow and numpy. The same input makes the same picture."""
import os
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

WIDTH, HEIGHT = 1600, 900
TIMES = 2  # drawn larger, then shrunk
W, H = WIDTH * TIMES, HEIGHT * TIMES
SHORE = 0.70  # where the lake begins
MOON = (0.775, 0.325, 0.060)  # x, y and radius, of the width


def color(text):
	return np.array([int(text[at:at + 2], 16) for at in (1, 3, 5)], float)


def blend(low, high, share):
	return low + (high - low) * share[..., None]


def noise(random, width, height, cells_x, cells_y, octaves):
	"""Clouds: 0 to 1."""
	total, weight, size = np.zeros((height, width)), 0., 1.
	for _ in range(octaves):
		grid = random.random((max(2, round(cells_y)) + 1, max(2, round(cells_x)) + 1)).astype(np.float32)
		total += size * np.asarray(Image.fromarray(grid).resize((width, height), Image.Resampling.BICUBIC))
		weight, size, cells_x, cells_y = weight + size, size / 2, cells_x * 2, cells_y * 2
	return np.clip(total / weight, 0, 1)


def ridge(random, base, height, cells, octaves=8, sharp=1.):
	"""The upper edge of mountains, for each column, as a share of the height."""
	total, weight, size, x = np.zeros(W), 0., 1., np.arange(W) / W
	for octave in range(octaves):
		points = random.random(int(cells) + 2)
		line = np.interp(x * cells, np.arange(len(points)), points)
		total += size * (1 - np.abs(2 * line - 1)) ** sharp
		weight, size, cells = weight + size, size * .5, cells * 2.03
	return (base - height * total / weight) * H


def sky(random):
	y, x = np.mgrid[0:H, 0:W].astype(np.float32)
	y, x = y / H, x / W
	stops = [(0., "#050c18"), (.22, "#0a1d33"), (.45, "#12405a"), (.60, "#2b7886"), (.68, "#8fb6a4"), (.72, "#e0c48c"), (1., "#e0c48c")]
	image = np.stack([np.interp(y, [at for at, _ in stops], [color(its)[channel] for _, its in stops]) for channel in range(3)], -1)
	# The stars, fewer near the horizon.
	stars = Image.new("L", (W, H))
	draw = ImageDraw.Draw(stars)
	for _ in range(900):
		at_x, at_y, bright = random.random() * W, random.random() ** 1.7 * H * .55, random.random() ** 3
		size = .6 + 1.7 * bright
		draw.ellipse((at_x - size, at_y - size, at_x + size, at_y + size), fill=int((70 + 185 * bright) * (1 - at_y / H / .6)))
	image += np.asarray(stars, float)[..., None] * np.array([.85, .95, 1.])
	# The moon and its light.
	far = np.hypot(x - MOON[0], (y - MOON[1]) * H / W)
	glow = np.exp(-far / .040) * .30 + np.exp(-far / .17) * .30
	image = blend(image, color("#a8e6e4"), np.clip(glow, 0, .6))
	disc = np.clip((MOON[2] - far) * W / 3, 0, 1)
	face = noise(random, W, H, 26, 15, 5)
	image = blend(image, blend(color("#7fa3a8"), color("#c4d8d3"), np.clip((face - .33) * 3.2, 0, 1)), disc)
	# Clouds in banks, brighter near the moon and at their upper edge; the lower ones are the nearer ones.
	light = np.clip(np.exp(-far / .16) * .95, 0, 1)
	for cells, least, low, high, strength in ((4, .47, -.05, .42, .55), (6, .49, .16, .60, .80), (9, .50, .34, .70, .85)):
		drift = noise(random, W, H, cells, cells * 1.9, 8)
		within = np.clip((y - low) / .12, 0, 1) * np.clip((high - y) / .14, 0, 1)
		veil = np.clip((drift - least) * 6.5, 0, 1) * within
		upper = np.clip((drift - np.pad(drift, ((26, 0), (0, 0)), "edge")[:H]) * 9 + .35, 0, 1)
		tone = blend(blend(color("#0d2638"), color("#2c6673"), np.clip(y * 1.6 - .1, 0, 1)), color("#5d98a1"), upper * .55)
		image = blend(image, blend(tone, color("#a9cfce"), light * (.35 + .65 * upper)), veil ** .8 * strength)
	return image


def mountains(image, random, line, near, far, lit, haze, snow=0.):
	"""The land below line: the side to the moon is brighter, and the foot is in the mist."""
	y = np.arange(H)[:, None]
	depth = np.clip((y - line[None, :]) / (H * .30), 0, 1)
	mask = np.clip(y - line[None, :] + .5, 0, 1)
	slope = np.gradient(np.convolve(np.pad(line, 24, "edge"), np.ones(49) / 49, "valid"))
	toward = np.where(np.arange(W) / W < MOON[0], 1, -1)
	rock = noise(random, W, H, 60, 24, 6)
	fold = np.clip(np.arange(W)[None, :] + ((noise(random, W, H, 14, 12, 5) - .5) * 900 * np.clip(depth * 5, 0, 1)).astype(int), 0, W - 1)  # not straight down
	shine = np.clip(-slope * toward * 1.0 + .18, 0, 1)[fold] * (1 - depth) ** 2 * np.clip((rock - .38) * 4, 0, 1)
	base = blend(blend(color(near), color(far), depth ** .8), color(lit), np.clip(shine, 0, 1) * .75)
	if snow:
		white = np.clip((rock - .42) * 7, 0, 1) * np.clip(1 - depth * snow, 0, 1)
		base = blend(base, color("#b5dcdf"), white * (.18 + .55 * np.clip(shine * 2, 0, 1)))
	return blend(blend(image, base, mask), color(haze), mask * depth ** 1.6 * .75)


class Castle:
	"""Walls and towers, in shares of the picture's width, beside each other around x with their foot at y."""

	def __init__(self, x, y, size):
		self.x, self.y, self.size = x * W, y * H, size * W
		self.stone, self.shade, self.roof, self.light = (Image.new("L", (W, H)) for _ in range(4))
		self.pens = [ImageDraw.Draw(its) for its in (self.stone, self.shade, self.roof, self.light)]

	def at(self, x, y):
		return self.x + x * self.size, self.y - y * self.size

	def box(self, pen, x0, y0, x1, y1, fill=255):
		left, bottom = self.at(x0, y0)
		right, top = self.at(x1, y1)
		self.pens[pen].rectangle((left, top, right, bottom), fill=fill)

	def shape(self, pen, points, fill=255):
		self.pens[pen].polygon([self.at(*point) for point in points], fill=fill)

	def teeth(self, x0, x1, y, size):
		count = max(2, round((x1 - x0) / size / 2))
		step = (x1 - x0) / (2 * count - 1)
		for each in range(count):
			self.box(0, x0 + 2 * each * step, y, x0 + (2 * each + 1) * step, y + size)

	def wall(self, x0, x1, low, high):
		self.box(0, x0, low, x1, high)
		self.teeth(x0, x1, high, .012)

	def window(self, x, y, size=.007, fill=255):
		self.box(3, x - size / 2, y, x + size / 2, y + size * 1.5, fill)
		left, top = self.at(x - size / 2, y + size * 2)
		right, bottom = self.at(x + size / 2, y + size)
		self.pens[3].ellipse((left, top, right, bottom), fill=fill)

	def tower(self, x, width, low, high, roof=0., flag=False, windows=()):
		half = width / 2
		self.box(0, x - half, low, x + half, high)
		self.box(1, x - half, low, x - half + width * .42, high)  # away from the moon
		wide = half * 1.28
		self.shape(0, [(x - half, high - .014), (x + half, high - .014), (x + wide, high), (x - wide, high)])
		self.box(0, x - wide, high, x + wide, high + .010)
		if roof:
			top = high + .010 + roof
			self.shape(2, [(x - wide * 1.12, high + .008), (x - wide * .45, high + .010 + roof * .42), (x, top), (x + wide * .45, high + .010 + roof * .42), (x + wide * 1.12, high + .008)])
			if flag:
				self.box(2, x - .0011, top - .004, x + .0011, top + .040)
				self.shape(2, [(x, top + .040), (x + .034, top + .034), (x + .024, top + .028), (x + .034, top + .020), (x, top + .021)])
		else:
			self.teeth(x - wide, x + wide, high + .010, .010)
		for y in windows:
			self.window(x + width * .08, y)

	def on(self, image, random):
		stone, roof, light = (np.asarray(its, float) / 255 for its in (self.stone, self.roof, self.light))
		y = (self.y - np.arange(H)[:, None]) / (self.size * .55)
		grain = noise(random, W, H, 300, 170, 3)
		walls = blend(color("#1b4553"), color("#0d2634"), np.clip(y, 0, 1) * np.ones((1, W))) * (.74 + .52 * grain[..., None])
		image = blend(image, walls, stone)
		soft = np.asarray(self.shade.filter(ImageFilter.GaussianBlur(9)), float) / 255
		image = blend(image, color("#071722"), soft * stone * .55)
		# An edge of light at the side of the moon.
		both = Image.fromarray((np.clip(stone + roof, 0, 1) * 255).astype(np.uint8))
		roofs = blend(color("#0c2f3d"), color("#14566a"), np.clip(y - .3, 0, 1) * np.ones((1, W))) * (.8 + .4 * grain[..., None])
		image = blend(image, roofs, roof)
		edge = np.clip(np.asarray(both, float) - np.asarray(ImageChops.offset(both, -5, 3), float), 0, 255) / 255
		image = blend(image, color("#9fe4e2"), edge * .60)
		warm = Image.fromarray((light * 255).astype(np.uint8))
		for size, strength in ((9, .75), (34, .7)):
			image = image + np.asarray(warm.filter(ImageFilter.GaussianBlur(size)), float)[..., None] / 255 * color("#ffa640") * strength * size / 9
		return blend(image, color("#ffd98a"), light)


def castle():
	its = Castle(.50, .672, .56)
	its.wall(-.205, .215, -.05, .052)
	its.wall(-.135, .150, 0, .098)
	its.tower(-.205, .046, -.05, .092, .062, windows=(.052,))
	its.tower(.215, .046, -.05, .086, .060, windows=(.048,))
	its.tower(-.135, .040, 0, .150, .072, windows=(.112, .072))
	its.tower(.150, .042, 0, .142, .074, True, windows=(.104, .066))
	its.tower(-.066, .050, 0, .186, .090, True, windows=(.150, .112))
	its.tower(.086, .046, 0, .200, .092, windows=(.164, .122))
	its.tower(.012, .092, 0, .232, .120)
	its.tower(.048, .022, .15, .262, .062)
	its.tower(-.024, .020, .15, .250, .056)
	for x, y in ((-.010, .196), (.030, .196), (.010, .160), (-.012, .124), (.034, .124)):
		its.window(x, y, .009)
	for x in (-.170, -.100, .118, .184):
		its.window(x, .026, .006, 210)
	# The gate.
	its.shape(1, [(-.030, -.05), (-.030, .012), (-.018, .030), (0, .036), (.018, .030), (.030, .012), (.030, -.05)])
	its.shape(3, [(-.020, -.05), (-.020, .008), (-.012, .020), (0, .025), (.012, .020), (.020, .008), (.020, -.05)], 200)
	return its


def pine(draw, random, x, y, size, fill):
	draw.rectangle((x - size * .018, y - size * .2, x + size * .018, y + size * .1), fill=fill)
	rows = 11
	for row in range(rows):
		top, wide = y - size + size * .88 * row / rows, size * (.035 + .235 * (row + 1) / rows)
		low = top + size * .17
		left, right = wide * (.8 + .4 * random.random()), wide * (.8 + .4 * random.random())
		draw.polygon([(x, top), (x + right * .45, low - size * .055), (x + right, low), (x + right * .5, low - size * .02), (x, low + size * .012), (x - left * .5, low - size * .02), (x - left, low), (x - left * .45, low - size * .055)], fill=fill)


def curve(points, steps=14):
	"""A smooth closed line through the points; one that is there twice stays a corner."""
	line, count = [], len(points)
	for each in range(count):
		a, b, c, d = (np.array(points[(each + by) % count], float) for by in (-1, 0, 1, 2))
		if np.allclose(b, c):
			continue
		for step in range(steps):
			t = step / steps
			line.append(tuple(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3)))
	return line


def hero(draw, x, y, size, fill):
	"""Seen from behind, looking at the castle: a cloak in the wind, a sword in the right hand and a shield on the left arm."""
	put = lambda points: [(x + its[0] * size, y - its[1] * size) for its in points]
	draw.polygon(put([(-.085, 0), (-.095, .06), (-.075, .42), (.0, .46), (.075, .42), (.10, .06), (.125, 0), (.045, 0), (.03, .30), (-.01, .30), (-.02, 0)]), fill=fill)
	draw.polygon(put(curve([(-.10, .80), (-.10, .80), (-.13, .60), (-.16, .36), (-.27, .13), (-.27, .13), (-.15, .15), (-.09, .10), (-.09, .10), (-.01, .14), (.07, .09), (.07, .09), (.10, .40), (.12, .62), (.10, .80), (.10, .80)])), fill=fill)
	draw.polygon(put(curve([(-.145, .77), (-.10, .825), (0, .85), (.10, .825), (.145, .77), (.13, .70), (-.13, .70)])), fill=fill)
	draw.ellipse((*put([(-.058, .965)])[0], *put([(.058, .825)])[0]), fill=fill)
	draw.polygon(put([(-.060, .90), (-.115, .985), (-.095, .92), (-.05, .87)]), fill=fill)  # the horns of the helmet
	draw.polygon(put([(.060, .90), (.115, .985), (.095, .92), (.05, .87)]), fill=fill)
	draw.polygon(put([(.10, .80), (.155, .76), (.205, .56), (.245, .43), (.20, .41), (.15, .54), (.09, .68)]), fill=fill)
	draw.polygon(put([(.215, .455), (.245, .465), (.355, .02), (.345, -.03), (.315, .01)]), fill=fill)
	draw.polygon(put([(.165, .405), (.175, .435), (.300, .468), (.305, .437)]), fill=fill)
	draw.polygon(put([(.213, .45), (.243, .46), (.225, .535), (.197, .525)]), fill=fill)
	draw.polygon(put(curve([(-.12, .72), (-.24, .74), (-.33, .69), (-.33, .69), (-.325, .52), (-.225, .37), (-.225, .37), (-.125, .50)])), fill=fill)


def words(font_file, image):
	"""The name in old gold: its edges are rounded, and the moon shines on them from the right."""
	font = ImageFont.truetype(font_file, 230)
	text, spread, line = "PATELLA", 12, int(H * .165)
	widths = [font.getlength(its) + spread for its in text]
	mask = Image.new("L", (W, H))
	draw, x = ImageDraw.Draw(mask), W / 2 - (sum(widths) - spread) / 2
	for letter, width in zip(text, widths):
		draw.text((x, line), letter, font=font, fill=255, anchor="ls")
		x += width
	soft = lambda its, size: np.asarray(its.filter(ImageFilter.GaussianBlur(size)), float) / 255
	inside = np.asarray(mask, float) / 255
	image = blend(image, color("#02080d"), np.clip(soft(ImageChops.offset(mask, 0, 8), 20) * 1.3, 0, .8))
	image = image + soft(mask, 60)[..., None] * color("#ffb050") * .22
	image = blend(image, color("#140c05"), soft(mask.filter(ImageFilter.MaxFilter(11)), 1.5))
	# Higher in the middle of a stroke than at its edge.
	high = soft(mask, 4) * 5 + soft(mask, 9) * 9
	down, right = np.gradient(high)
	shine = np.clip((down * .8 - right * .6) * 1.5, -1, 1)
	share = np.clip((np.arange(H) - (line - 170)) / 170, 0, 1)
	stops = [(0, "#f3d58f"), (.55, "#cf9a47"), (1, "#8d5a24")]
	metal = np.stack([np.interp(share, [at for at, _ in stops], [color(its)[channel] for _, its in stops]) for channel in range(3)], -1)[:, None, :] * np.ones((1, W, 1))
	metal *= .92 + .16 * noise(np.random.default_rng(1), W, H, 260, 150, 3)[..., None]
	metal = blend(blend(metal, color("#fff6d8"), np.clip(shine, 0, 1) * .85), color("#3d220b"), np.clip(-shine, 0, 1) * .75)
	return blend(image, metal, inside)


def main():
	font_file, skin = sys.argv[1:]
	random = np.random.default_rng(772)
	image = sky(random)
	image = mountains(image, random, ridge(random, .70, .40, 5, sharp=1.3), "#1d5064", "#3b8391", "#8fd3d6", "#8fb8a8", 1.7)
	image = mountains(image, random, ridge(random, .72, .27, 7, sharp=1.2), "#123a4c", "#2a6a79", "#64b3bb", "#7fae9f", 2.6)
	hill = (.705 - .062 * np.exp(-((np.arange(W) / W - .50) / .165) ** 4)) * H + (noise(random, W, 1, 90, 2, 4)[0] - .5) * 26
	image = mountains(image, random, ridge(random, .725, .11, 11), "#0c2b3a", "#1a4d5b", "#2f7884", "#4f8d8c")
	image = castle().on(image, random)
	image = mountains(image, random, hill, "#0a2430", "#0c2c38", "#2c707b", "#12404b")
	# Trees at the other shore.
	trees = Image.new("L", (W, H))
	draw = ImageDraw.Draw(trees)
	for _ in range(520):
		x = random.random() * W
		if abs(x / W - .50) > .035:
			away = abs(x / W - .5)
			pine(draw, random, x, max(np.interp(x, np.arange(W), hill), H * .668) + random.random() * 34, (34 + 34 * random.random()) * (1 + away), 255)
	image = blend(image, color("#081d28"), np.asarray(trees, float) / 255)

	# The lake: what is above it, upside down, in small waves.
	shore = int(SHORE * H)
	rows = np.arange(H - shore)
	depth = rows / len(rows)
	waves = noise(random, W, H - shore, 70, 150, 4) - .5
	above = np.clip(shore - 1 - (rows * 1.45).astype(int)[:, None] + (waves * 40 * (.2 + depth[:, None])).astype(int), 0, shore - 1)
	aside = np.clip(np.arange(W)[None, :] + (waves * 90 * (.1 + depth[:, None])).astype(int), 0, W - 1)
	water = image[above, aside]
	water = blend(water * np.array([.62, .74, .80]), color("#06141d"), np.clip(.12 + depth * .85, 0, .93)[:, None] * np.ones((1, W)))
	track = np.exp(-((np.arange(W)[None, :] / W - MOON[0]) / (.020 + .055 * depth[:, None])) ** 2) * np.clip((waves + .02) * 8, 0, 1) * (1 - depth[:, None] * .6)
	image[shore:] = blend(water, color("#a9d6d3"), track * .60)
	# Mist over the shore.
	y = np.arange(H)[:, None] / H
	mist = np.exp(-((y - SHORE) / .022) ** 2) * noise(random, W, H, 7, 40, 5)
	image = blend(image, color("#9fd0cc"), np.clip(mist * .75, 0, 1))

	# The nearest: a rock with the hero, and tall pines at both sides.
	front = Image.new("L", (W, H))
	draw = ImageDraw.Draw(front)
	x = np.arange(0, W, 4)
	rough = noise(random, W, 1, 160, 2, 5)[0][::4] - .5
	ground = (.985 - .150 * np.exp(-((x / W - .365) / .075) ** 4) - .17 * np.clip(1 - x / W / .17, 0, 1) ** 1.2 - .20 * np.clip((x / W - .80) / .20, 0, 1) ** 1.3 + rough * .035) * H
	draw.polygon([(0, H), *zip(x.tolist(), ground.tolist()), (W, H)], fill=255)
	for _ in range(1500):  # grass
		at = random.random() * W
		low = float(np.interp(at, x, ground))
		draw.line((at, low + 6, at + (random.random() - .4) * 16, low - 8 - 20 * random.random()), fill=255, width=3)
	for at, size in ((-.005, 1020), (.050, 760), (.095, 560), (.132, 400), (1.0, 1160), (.952, 900), (.905, 690), (.868, 480), (.838, 330)):
		pine(draw, random, at * W, float(np.interp(at * W, x, ground)) + 30, size, 255)
	hero(draw, .365 * W, float(np.interp(.365 * W, x, ground)) + 8, 300, 255)
	shape = np.asarray(front, float) / 255
	image = blend(image, blend(color("#041017"), color("#071a23"), noise(random, W, H, 90, 50, 4)), shape)
	rim = np.clip(np.asarray(front, float) - np.asarray(ImageChops.offset(front, -4, 4), float), 0, 255) / 255
	image = blend(image, color("#66c3c8"), rim * .42 * np.exp(-((np.arange(W)[None, :] / W - .45) / .36) ** 2))
	# Sparks in the air.
	sparks = Image.new("L", (W, H))
	draw = ImageDraw.Draw(sparks)
	for _ in range(70):
		at_x, at_y, size = random.random() * W, (.62 + .36 * random.random()) * H, 1.5 + 2.5 * random.random()
		draw.ellipse((at_x - size, at_y - size, at_x + size, at_y + size), fill=int(90 + 150 * random.random()))
	image = image + (np.asarray(sparks, float) + 2.2 * np.asarray(sparks.filter(ImageFilter.GaussianBlur(9)), float))[..., None] / 255 * color("#7fe9e4") * .8

	y, x = np.mgrid[0:H, 0:W].astype(np.float32)
	image *= np.clip(1.10 - .62 * np.hypot((x / W - .5) * 1.05, (y / H - .5) * .95) ** 2, 0, 1)[..., None]
	image = words(font_file, image)
	small = np.asarray(Image.fromarray(np.clip(image, 0, 255).astype(np.uint8)).resize((WIDTH, HEIGHT), Image.Resampling.LANCZOS), float)
	os.makedirs(os.path.join(skin, "images"), exist_ok=True)
	Image.fromarray(np.clip(small, 0, 255).astype(np.uint8)).save(os.path.join(skin, "images", "background.png"), optimize=True)


if __name__ == "__main__":
	main()
