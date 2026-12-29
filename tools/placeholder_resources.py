"""Write neutral placeholder pictures for src/res/Patella.rc, for builds without Tibia.exe.

Usage: python -I tools/placeholder_resources.py <outdir>

Hosted CI builds the full client but has no Tibia.exe and must never get it; others may have none. Patella.rc takes
cursor_132.cur, cursor_137.cur and icon_128.ico from the include path; on a machine with Tibia.exe they come from
tools/extract_resources.py. Here the same file names hold a crosshair, a magnifier and a solid square (the icon), each
calculated from the few lines below; they are not CipSoft's pictures and not made from them.

cmake/Resources.cmake says when a build gets them. resources.tsv (the marker the build depends on) says what they are.
"""

import os
import struct
import sys

SIZE = 32


def rows_top_down(pixel):
	"""The 1-bit rows of a SIZE x SIZE picture, each 4 bytes wide, pixel(x, y) True for a set bit."""
	rows = []
	for y in range(SIZE):
		value = 0
		for x in range(SIZE):
			value = (value << 1) | (1 if pixel(x, y) else 0)
		rows.append(struct.pack(">I", value))
	return rows


def dib(xor_pixel, and_pixel):
	"""A BITMAPINFOHEADER with a two-colour table, the XOR mask, then the AND mask (both bottom-up)."""
	header = struct.pack("<IiiHHIIiiII", 40, SIZE, SIZE * 2, 1, 1, 0, 0, 0, 0, 2, 0)
	table = struct.pack("<II", 0x00000000, 0x00ffffff)
	xor_rows = b"".join(reversed(rows_top_down(xor_pixel)))
	and_rows = b"".join(reversed(rows_top_down(and_pixel)))
	return header + table + xor_rows + and_rows


def inside(x, y, inset=4):
	return inset <= x < SIZE - inset and inset <= y < SIZE - inset


def crosshair(x, y):
	"""Four triangles that point at the middle."""
	dx, dy = abs(x - 16), abs(y - 16)
	along, across = max(dx, dy), min(dx, dy)
	return along <= 9 and across <= along - 4


def magnifier(x, y):
	"""A lens with a glint, and a handle to the lower right."""
	dx, dy = x - 13, y - 13
	square = dx * dx + dy * dy
	is_ring = 36 <= square <= 60
	is_glint = 9 <= square <= 13 and dx < 0 and dy < 0
	is_handle = square > 60 and abs(dx - dy) <= 2 and 11 <= dx + dy <= 25
	return is_ring or is_glint or is_handle


# By file name: the shape, and the hot spot, which is the middle of the crosshair or of the lens.
CURSORS = {"cursor_132.cur": (crosshair, 16, 16), "cursor_137.cur": (magnifier, 13, 13)}


def cursor_file(name):
	"""A monochrome .cur: the shape in white with a black outline one pixel wide; the rest is transparent."""
	shape, hot_x, hot_y = CURSORS[name]
	near = (-1, 0, 1)
	image = dib(shape, lambda x, y: not any(shape(x + i, y + j) for i in near for j in near))
	directory = struct.pack("<HHH", 0, 2, 1) + struct.pack("<BBBBHHII", SIZE, SIZE, 2, 0, hot_x, hot_y, len(image), 22)
	return directory + image


def icon_file():
	"""A monochrome .ico: a solid white square on a transparent background."""
	image = dib(inside, lambda x, y: not inside(x, y))
	directory = struct.pack("<HHH", 0, 1, 1) + struct.pack("<BBBBHHII", SIZE, SIZE, 2, 0, 1, 1, len(image), 22)
	return directory + image


def main(argv):
	if len(argv) != 2:
		print(__doc__.strip().splitlines()[2], file=sys.stderr)
		return 2
	outdir = argv[1]
	os.makedirs(outdir, exist_ok=True)
	files = {name: cursor_file(name) for name in CURSORS} | {"icon_128.ico": icon_file()}
	for name, data in files.items():
		with open(os.path.join(outdir, name), "wb") as f:
			f.write(data)
	with open(os.path.join(outdir, "resources.tsv"), "w", encoding="utf-8", newline="\n") as f:
		f.write("placeholder resources (tools/placeholder_resources.py); not Tibia.exe's pictures\n")
	print("%d placeholder files written to %s" % (len(files), outdir))
	return 0


if __name__ == "__main__":
	sys.exit(main(sys.argv))
