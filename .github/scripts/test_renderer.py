#!/usr/bin/env python3
"""Draws the HUD of Relay with Vulkan or DirectX 12, and checks that it's there.

usage: test_renderer.py <dhewm3> <vulkan|d3d12>
Set the variable SCREENSHOTS to a folder to keep the picture. The 3D view is still black."""

import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

NAMES = {"vulkan": "Vulkan", "d3d12": "DirectX 12"}


def bright_pixels(path):
	data = path.read_bytes()
	start, _, width, height, _, bits = struct.unpack_from("<IIiiHH", data, 10)
	if data[:2] != b"BM" or bits != 24:
		sys.exit(f"{path} has an unexpected format")
	print(f"screenshot with {width} x {height} pixels")
	row = (width * 3 + 3) // 4 * 4

	def is_bright(x, y):
		# the rows start at the bottom
		pixel = start + (height - 1 - y) * row + x * 3
		return max(data[pixel:pixel + 3]) > 100

	# a rough picture for the log
	for top in range(0, height, 16):
		print("".join("#" if any(is_bright(x, y) for y in range(top, min(top + 16, height), 2) for x in range(left, min(left + 8, width), 2)) else "."
			for left in range(0, width, 8)))
	return sum(1 for y in range(height) for x in range(width) if is_bright(x, y))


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
	count = bright_pixels(pictures[0])
	print(f"{count} bright pixels")
	if count < 500:
		sys.exit("the HUD isn't there")


main()
