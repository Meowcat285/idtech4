#!/usr/bin/env python3
"""Draws the first room of Relay with Vulkan or DirectX 12, and checks that the room and the HUD are there.

usage: test_renderer.py <dhewm3> <vulkan|d3d12>
Set the variable SCREENSHOTS to a folder to keep the picture."""

import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

NAMES = {"vulkan": "Vulkan", "d3d12": "DirectX 12"}


def count_pixels(path):
	"""How many pixels of the room are lit, from 0 to 1, and how many belong to the number at the bottom left"""
	data = path.read_bytes()
	start, _, width, height, _, bits = struct.unpack_from("<IIiiHH", data, 10)
	if data[:2] != b"BM" or bits != 24:
		sys.exit(f"{path} has an unexpected format")
	print(f"screenshot with {width} x {height} pixels")
	row = (width * 3 + 3) // 4 * 4

	def color(x, y):
		# the rows start at the bottom, and blue comes first
		pixel = start + (height - 1 - y) * row + x * 3
		return data[pixel:pixel + 3]

	# a rough picture for the log
	for top in range(0, height, 16):
		print("".join(" .:-=+*#%@"[max(color(left + 4, min(top + 8, height - 1))) * 10 // 256] for left in range(0, width - 4, 8)))
	lit = sum(1 for y in range(0, height, 2) for x in range(0, width, 2) if max(color(x, y)) > 40) / (width * height / 4)
	corner = [color(x, y) for y in range(height * 9 // 10, height) for x in range(width // 5)]
	return lit, sum(1 for blue, green, red in corner if blue > 150 and green > 150 and red < 170)


def main():
	program = Path(sys.argv[1]).resolve()
	api = sys.argv[2]
	root = Path(__file__).resolve().parents[2]
	save = Path(tempfile.mkdtemp())
	command = [program, "+set", "fs_basepath", root, "+set", "fs_project", root / "samples" / "relay", "+set", "fs_savepath", save,
		"+set", "r_fullscreen", "0", "+set", "r_mode", "-1", "+set", "r_customWidth", "640", "+set", "r_customHeight", "480",
		"+set", "r_graphicsApi", api, "+set", "r_graphicsValidation", os.environ.get("VALIDATION", "1"), "+set", "r_graphicsSoftware", "1",
		"+exec", "test.cfg"]
	(save / "relay").mkdir()
	(save / "relay" / "test.cfg").write_text("r_screenshotFormat 1\nmap relay\nwait 60\nscreenshot hud.bmp\nconDump log.txt\nquit\n")
	try:
		result = subprocess.run([str(part) for part in command], timeout=120).returncode
	except subprocess.TimeoutExpired:
		result = "timeout"

	logs = list(save.rglob("log.txt"))
	log = logs[0].read_text(errors="replace") if logs else ""
	print(log)
	if result != 0:
		sys.exit(f"the engine ended with {result}")
	for problem in ("Using OpenGL instead", "Validation Error", "D3D12 ERROR"):
		if problem in log:
			sys.exit(f"found in the log: {problem}")
	if f"Initializing {NAMES[api]}" not in log:
		sys.exit(f"it didn't use {NAMES[api]}")
	pictures = list(save.rglob("hud.bmp"))
	if not pictures:
		sys.exit("there is no screenshot")
	if "SCREENSHOTS" in os.environ:
		folder = Path(os.environ["SCREENSHOTS"])
		folder.mkdir(parents=True, exist_ok=True)
		shutil.copy(pictures[0], folder / f"{api}.bmp")
	lit, number = count_pixels(pictures[0])
	print(f"{lit:.0%} of the picture is lit, and the number has {number} pixels")
	if lit < 0.3:
		sys.exit("the room isn't there")
	if number < 50:
		sys.exit("the HUD isn't there")


main()
