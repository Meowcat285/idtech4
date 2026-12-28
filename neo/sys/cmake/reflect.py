#!/usr/bin/env python3
"""Writes the C++ file that describes the marked types of a module, see idlib/ReflectionMarks.h.

This doesn't understand C++ in general. It only looks for marks, and for the names of the variables and
enum values next to them. The C++ compiler works out everything else, like their types, when it compiles
the file. Anything that can't be read is an error, nothing is left out silently.

Only needs Python itself. CMake runs this, see Reflection.cmake.
"""

import argparse
import re
import sys
from pathlib import Path

TYPE_MARKS = ("SCRIPT_TYPE",)
ENUM_MARKS = ("SCRIPT_ENUM", "SCRIPT_ENUM_CONSTANTS")
MEMBER_MARKS = ("SCRIPT_VAR", "SCRIPT_VARS_INSIDE")
VALUE_MARKS = ("NOT_IN_SCRIPTS",)
MARKS = TYPE_MARKS + ENUM_MARKS + MEMBER_MARKS + VALUE_MARKS

ANY_MARK = re.compile(r"\b(?:" + "|".join(MARKS) + r")\b")
TOKEN = re.compile(r"""
	(?P<comment>//(?:\\\r?\n|[^\n])*|/\*.*?\*/)
	|(?P<string>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')
	|(?P<directive>^[ \t]*\#(?:\\\r?\n|/\*.*?\*/|(?!//|/\*)[^\n])*)
	|(?P<word>[A-Za-z_]\w*)
	|(?P<number>\.?\d(?:'(?=\w)|[\w.])*)
	|(?P<symbol>::|->|[^\s\w])
""", re.S | re.M | re.X)
CLOSING = {"(": ")", "[": "]", "{": "}"}
PROTOTYPES = ("CLASS_PROTOTYPE", "ABSTRACT_PROTOTYPE")


class ReadError(Exception):
	def __init__(self, line, text):
		super().__init__(text)
		self.line = line


class Token:
	__slots__ = ("kind", "text", "line")

	def __init__(self, kind, text, line):
		self.kind = kind
		self.text = text
		self.line = line


class Member:
	def __init__(self, name, path, line):
		self.name = name
		self.path = path			# like the name, or c.point for a variable inside of the member c
		self.line = line


class Type:
	def __init__(self, name, mark, line):
		self.name = name
		self.mark = mark			# None for an entity class
		self.line = line
		self.header = None
		self.members = []			# or the values of an enum


def tokenize(text):
	tokens = []
	line = 1
	last = 0
	for match in TOKEN.finditer(text):
		line += text.count("\n", last, match.start())
		last = match.start()
		if match.lastgroup != "comment":
			tokens.append(Token(match.lastgroup, match.group(), line))
	return tokens


def find_end(tokens, start):
	"""Returns the index of the bracket that closes the one at start."""
	stack = []
	for i in range(start, len(tokens)):
		token = tokens[i]
		if token.kind != "symbol":
			continue
		if token.text in CLOSING:
			stack.append(CLOSING[token.text])
		elif token.text in CLOSING.values():
			if token.text != stack.pop():
				raise ReadError(token.line, f"'{token.text}' doesn't fit the '{tokens[start].text}' in line {tokens[start].line}")
			if not stack:
				return i
	raise ReadError(tokens[start].line, f"nothing closes this '{tokens[start].text}'")


def check_directives(tokens, what):
	for token in tokens:
		if token.kind == "directive":
			raise ReadError(token.line, f"{what} with marks can't contain lines like {token.text.split()[0]}, because this can't tell what the compiler sees")


def split(tokens):
	"""Splits a list at its commas, but not at those inside of brackets."""
	parts = [[]]
	i = 0
	while i < len(tokens):
		end = find_end(tokens, i) if tokens[i].kind == "symbol" and tokens[i].text in CLOSING else i
		if tokens[i].text == ",":
			parts.append([])
		else:
			parts[-1] += tokens[i:end + 1]
		i = end + 1
	return parts


def variable_names(declaration, mark):
	"""Returns the tokens of the names in a declaration like: idVec3 origin, points[ 4 ]"""
	names = []
	bad = ReadError(mark.line, f"{mark.text} has to be in front of a variable")

	if not declaration or declaration[0].text in ("static", "typedef", "friend", "using", "class", "struct", "union", "enum", "virtual", "template"):
		raise bad
	for part in split_declaration(declaration):
		name = None
		for token in part:
			if token.kind == "word":
				name = token
		if name is None:
			raise bad
		names.append(name)
	return names


def split_declaration(declaration):
	"""Returns the words in front of every comma, without template parameters, sizes and values."""
	parts = [[]]
	depth = 0
	skip = False
	i = 0
	while i < len(declaration):
		token = declaration[i]
		if token.text == "(":
			raise ReadError(token.line, "only plain variables can be marked, not functions or pointers to them")
		if token.text in ("[", "{"):
			i = find_end(declaration, i)
		elif skip and token.text != ",":
			pass
		elif token.text == "<":
			depth += 1
		elif token.text == ">":
			depth -= 1
		elif depth:
			pass
		elif token.text == ",":
			parts.append([])
			skip = False
		elif token.text == "=":
			skip = True
		elif token.text == ":":
			raise ReadError(token.line, "bit fields can't be marked, because they have no address")
		else:
			parts[-1].append(token)
		i += 1
	return parts


def read_members(tokens, used):
	"""Reads the marked variables of a class from the tokens between its brackets."""
	members = []
	i = 0
	check_directives(tokens, "a class")
	while i < len(tokens):
		if tokens[i].kind == "symbol" and tokens[i].text in CLOSING:
			i = find_end(tokens, i) + 1
			continue
		if tokens[i].text not in MEMBER_MARKS:
			i += 1
			continue

		mark = tokens[i]
		used.add(id(mark))
		inside = None
		i += 1
		if mark.text == "SCRIPT_VARS_INSIDE":
			if i == len(tokens) or tokens[i].text != "(":
				raise ReadError(mark.line, f"{mark.text} needs a list of names")
			end = find_end(tokens, i)
			inside = split(tokens[i + 1:end])
			i = end + 1

		start = i
		while i < len(tokens) and tokens[i].text != ";":
			i = find_end(tokens, i) + 1 if tokens[i].kind == "symbol" and tokens[i].text in CLOSING else i + 1
		for name in variable_names(tokens[start:i], mark):
			if inside is None:
				members.append(Member(name.text, name.text, name.line))
				continue
			for part in inside:
				if len(part) != 1 or part[0].kind != "word":
					raise ReadError(mark.line, f"{mark.text} needs a list of names")
				members.append(Member(part[0].text, f"{name.text}.{part[0].text}", part[0].line))
	return members


def read_values(tokens, used):
	"""Reads the values of an enum from the tokens between its brackets."""
	values = []
	check_directives(tokens, "an enum")
	for part in split(tokens):
		hidden = False
		if part and part[0].text in VALUE_MARKS:
			used.add(id(part[0]))
			hidden = True
			part = part[1:]
		if not part:
			if hidden:
				raise ReadError(tokens[-1].line, "NOT_IN_SCRIPTS has to be in front of a value")
			continue			# after the last comma
		if part[0].kind != "word" or (len(part) > 1 and part[1].text != "="):
			raise ReadError(part[0].line, f"'{part[0].text}' isn't a value that this can read")
		# the number of values isn't one of them
		if not hidden and not part[0].text.startswith("NUM_"):
			values.append(Member(part[0].text, part[0].text, part[0].line))
	return values


def find_body(tokens, start):
	"""Returns the index of the { after the class or enum at start, or None if it's only mentioned."""
	for i in range(start + 1, len(tokens)):
		if tokens[i].text == "{":
			return i
		if tokens[i].kind == "directive" or tokens[i].text in (";", "(", ")", ">", "=", "*", "&"):
			break
	return None


def type_name(tokens, start, body, end, is_typedef):
	if is_typedef and end + 1 < len(tokens) and tokens[end + 1].kind == "word":
		return tokens[end + 1].text
	name = start + 1
	if tokens[start].text == "enum" and tokens[name].text in ("class", "struct"):
		name += 1
	if name < body and tokens[name].kind == "word":
		return tokens[name].text
	raise ReadError(tokens[start].line, "a marked type needs a name")


def read_header(text):
	"""Returns the types in a header that have marks."""
	types = []
	used = set()
	tokens = tokenize(text)

	i = 0
	while i < len(tokens):
		mark = None
		if tokens[i].text in TYPE_MARKS + ENUM_MARKS:
			mark = tokens[i]
			used.add(id(mark))
			i += 1
		is_typedef = i < len(tokens) and tokens[i].text == "typedef"
		if is_typedef:
			i += 1

		keywords = ("class", "struct", "enum")
		if mark:
			keywords = ("enum",) if mark.text in ENUM_MARKS else ("class", "struct")
		body = find_body(tokens, i) if i < len(tokens) and tokens[i].text in keywords else None
		if body is None:
			if mark:
				raise ReadError(mark.line, f"{mark.text} has to be in front of {'an enum' if mark.text in ENUM_MARKS else 'a class or struct'}")
			i += 1
			continue

		start = i
		if not mark and tokens[start].text == "enum":
			i += 1
			continue
		end = find_end(tokens, body)
		inner = tokens[body + 1:end]
		if not mark and not any(token.text in MEMBER_MARKS for token in inner):
			i = end + 1
			continue

		type = Type(type_name(tokens, start, body, end, is_typedef), mark.text if mark else None, tokens[start].line)
		if tokens[start].text == "enum":
			type.members = read_values(inner, used)
			if not type.members:
				raise ReadError(type.line, f"{type.name} has no values")
		else:
			type.members = read_members(inner, used)
			if not mark and not any(token.text in PROTOTYPES for token in inner):
				raise ReadError(type.line, f"{type.name} has marks, but neither SCRIPT_TYPE nor CLASS_PROTOTYPE")
		types.append(type)
		i = end + 1

	for token in tokens:
		if token.kind == "word" and token.text in MARKS and id(token) not in used:
			raise ReadError(token.line, f"{token.text} has no effect here")
	return types


def quote(text):
	return '"' + text.replace("\\", "/").replace('"', '\\"') + '"'


class Writer:
	"""Collects lines. Compiler errors in a row about a header are shown in that header."""

	def __init__(self, path):
		self.path = path
		self.lines = []

	def add(self, *lines):
		self.lines += lines

	def add_for(self, header, line, text):
		self.add(f"#line {line} {quote(header.as_posix())}", text)

	def end_header(self):
		self.add(f"#line {len(self.lines) + 2} {quote(self.path.as_posix())}")


def write_enum(out, type):
	flag = "TYPE_SCRIPT" if type.mark == "SCRIPT_ENUM" else "TYPE_SCRIPT_CONSTANTS"
	out.add("", f"static const enumValue_t values_{type.name}[] = {{")
	for value in type.members:
		out.add_for(type.header, value.line, f"\t{{ \"{value.name}\", static_cast<int>( {type.name}::{value.path} ) }},")
	out.end_header()
	out.add("\t{ NULL, 0 }", "};")
	out.add(f"static idTypeDescription type_{type.name}( \"{type.name}\", {flag}, values_{type.name} );")


def write_class(out, type):
	base = type.name if type.mark else "idClass"
	flag = "TYPE_SCRIPT" if type.mark else "TYPE_ENTITY"
	functions = f"Type_GetFunctions< {type.name} >()" if type.mark else "NULL"
	out.add("")
	out.add("template<>", f"struct idTypeMembers< {type.name} > {{")
	out.add(f"\ttypedef {type.name} type_t;", f"\ttypedef {base} base_t;", "\tstatic const typeMember_t list[];", "};")
	out.add(f"const typeMember_t idTypeMembers< {type.name} >::list[] = {{")
	for member in type.members:
		out.add_for(type.header, member.line, f"\tTYPE_MEMBER( {member.name}, {member.path} ),")
	out.end_header()
	out.add("\t{ NULL, MEMBER_BOOL, 0 }", "};")
	out.add(f"static idTypeDescription type_{type.name}( \"{type.name}\", {flag}, idTypeMembers< {type.name} >::list, {functions} );")


def write_source(types, output):
	out = Writer(output)
	out.add("// generated by sys/cmake/reflect.py from the marks in the headers", "")
	out.add('#include "sys/platform.h"', '#include "idlib/Reflection.h"', '#include "Entity.h"', '#include "Game_local.h"')
	for header in sorted({type.header for type in types}):
		out.add(f"#include {quote(header.as_posix())}")
	for type in sorted(types, key=lambda type: type.name):
		if type.mark in ENUM_MARKS:
			write_enum(out, type)
		else:
			write_class(out, type)
	return "\n".join(out.lines) + "\n"


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
	parser.add_argument("--files", required=True, type=Path, help="text file with the headers and source files to read, one in each line")
	parser.add_argument("--output", required=True, type=Path, help="the C++ file, which is only written if it changes")
	args = parser.parse_args()

	types = []
	errors = 0
	for path in args.files.read_text(encoding="utf-8").splitlines():
		path = Path(path)
		# some comments aren't UTF-8, but names are ASCII
		text = path.read_text(encoding="utf-8", errors="replace")
		if path.name == "ReflectionMarks.h" or not ANY_MARK.search(text):
			continue
		try:
			if path.suffix != ".h":
				for token in tokenize(text):
					if token.text in MARKS:
						raise ReadError(token.line, f"{token.text} only works in a header, because the generated code has to include it")
				continue
			for type in read_header(text):
				type.header = path
				same = next((other for other in types if other.name == type.name), None)
				if same:
					raise ReadError(type.line, f"{type.name} is also in {same.header}")
				types.append(type)
		except ReadError as error:
			# the format that compilers use, so that development environments can jump to the line
			position = f"{path}({error.line})" if sys.platform == "win32" else f"{path}:{error.line}"
			print(f"{position}: error: {error}", file=sys.stderr)
			errors += 1
	if errors:
		return 1

	source = write_source(types, args.output)
	if not args.output.exists() or args.output.read_text(encoding="utf-8") != source:
		args.output.parent.mkdir(parents=True, exist_ok=True)
		args.output.write_text(source, encoding="utf-8")
	return 0


if __name__ == "__main__":
	sys.exit(main())
