#!/usr/bin/env python3
"""Renames the decl files of a project to .decl, see docs/Decls.md.

Every type of decl had its own extension before, like .mtr for materials, and a file could leave out the type of
its decls. Now every decl needs its type, so this also adds the ones that are missing.

Files that already end in .decl stay as they are, so it can be run again.
"""

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# folder, extension, and the type of the decls that don't have one
OLD_FILES = [
	("materials", ".mtr", "material"),
	("skins", ".skin", "skin"),
	("sound", ".sndshd", "sound"),
	("def", ".def", "entityDef"),
	("fx", ".fx", "fx"),
	("particles", ".prt", "particle"),
	("af", ".af", "articulatedFigure"),
	("navigation", ".nav", "navigation"),
]

# spaces and comments, or a brace, or a word
TOKEN = re.compile(r'(\s+|//[^\n]*|/\*.*?\*/)|([{}])|("[^"\n]*"|(?:(?!//|/\*)[^\s{}"])+|")', re.DOTALL)


def add_types(text, decl_type):
	"""Writes the type in front of every decl that only has a name before its brace."""
	places = []
	words = []
	depth = 0
	for token in TOKEN.finditer(text):
		if token[2] == "{":
			if depth == 0 and len(words) == 1:
				places.append(words[0])
			depth += 1
			words = []
		elif token[2] == "}":
			depth = max(depth - 1, 0)
		elif token[3] and depth == 0:
			words.append(token.start())
	for place in reversed(places):
		text = text[:place] + decl_type + " " + text[place:]
	return text


def rename_files(content):
	"""Returns how many files were renamed, and how many couldn't be."""
	renamed = failed = 0
	for folder, extension, decl_type in OLD_FILES:
		files = [path for path in (content / folder).rglob("*") if path.suffix.lower() == extension and path.is_file()]
		for path in sorted(files):
			target = path.with_suffix(".decl")
			if target.exists():
				print(f"{path}: {target.name} already exists", file=sys.stderr)
				failed += 1
				continue
			# any bytes stay the same with this encoding
			old = path.read_bytes().decode("latin-1")
			new = add_types(old, decl_type)
			path.rename(target)
			if new != old:
				target.write_bytes(new.encode("latin-1"))
				print(f"{target}: added missing types")
			renamed += 1
	return renamed, failed


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("project", nargs="*", type=Path, help="folder of a project (default: the files of the engine and its samples)")
	args = parser.parse_args()

	if args.project:
		folders = [path / "content" if (path / "content").is_dir() else path for path in args.project]
		for path in folders:
			if not path.is_dir():
				parser.error(f"{path} isn't a folder")
	else:
		folders = [ROOT / "base", ROOT / "neo/tools/editor/viewporttest/base"]
		folders += sorted(ROOT.glob("samples/*/content")) + sorted(ROOT.glob("templates/*/content"))

	results = [rename_files(path) for path in folders]
	print(f"renamed {sum(renamed for renamed, _ in results)} files")
	return 1 if any(failed for _, failed in results) else 0


if __name__ == "__main__":
	sys.exit(main())
