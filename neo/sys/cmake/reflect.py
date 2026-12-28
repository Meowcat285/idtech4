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

TYPE_MARKS = ("SCRIPT_TYPE", "SAVE_MEMBERS")
ENUM_MARKS = ("SCRIPT_ENUM", "SCRIPT_ENUM_CONSTANTS", "KEY_ENUM")
KEY_MARKS = {"KEY": 2, "KEY_RANGE": 4, "KEY_OPTIONS": 4}		# with the number of their parameters
MEMBER_MARKS = ("SCRIPT_VAR", "SCRIPT_VARS_INSIDE", "NOT_SAVED") + tuple(KEY_MARKS)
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
NEO = Path(__file__).absolute().parents[2]
CLOSING = {"(": ")", "[": "]", "{": "}"}
CLASS_PROTOTYPES = ("CLASS_PROTOTYPE", "ABSTRACT_PROTOTYPE")
DECL_PROTOTYPES = ("DECL_PROTOTYPE",)
TYPE_WORDS = ("class", "struct", "union", "enum")
NO_VARIABLE = ("typedef", "friend", "using", "template", "virtual", "extern")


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
		self.in_scripts = False
		self.saved = False
		self.key = None				# or a Key


class Key:
	def __init__(self, mark, args, description):
		self.mark = mark
		self.args = args			# as C++ code
		self.description = description


class Type:
	def __init__(self, name, mark, line):
		self.name = name
		self.mark = mark			# SCRIPT_TYPE, one of ENUM_MARKS or None
		self.is_entity = False
		self.line = line
		self.header = None
		self.members = []			# or the values of an enum

	def is_in_engine(self):
		"""Returns True for something with keys that isn't in the game library."""
		return not self.mark and not self.is_entity and NEO in self.header.parents and NEO / "game" not in self.header.parents


def tokenize(text, comments=None):
	"""Returns the tokens without comments. The last comment of every line is added to the dictionary."""
	tokens = []
	line = 1
	last = 0
	for match in TOKEN.finditer(text):
		line += text.count("\n", last, match.start())
		last = match.start()
		if match.lastgroup != "comment":
			tokens.append(Token(match.lastgroup, match.group(), line))
		elif comments is not None:
			comments[line] = " ".join(match.group().strip("/*").split())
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


def variable_names(declaration, position):
	"""Returns the tokens of the names in a declaration like: idVec3 origin, points[ 4 ]"""
	names = []
	for part in split_declaration(declaration):
		name = None
		for token in part:
			if token.kind == "word":
				name = token
		if name is None:
			raise ReadError(position.line, "this can't find the name of the variable")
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
		if token.text == "(" and not depth and not skip:
			raise ReadError(token.line, "only plain variables can be described, not functions or pointers to them")
		if token.text in ("[", "{", "("):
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
			raise ReadError(token.line, "bit fields can't be described, because they have no address")
		else:
			parts[-1].append(token)
		i += 1
	return parts


def split_statements(tokens):
	"""Splits what is between the brackets of a class into declarations, without labels like public:"""
	statements = []
	start = 0
	i = 0
	while i < len(tokens):
		text = tokens[i].text
		if text == ":" and i == start + 1 and tokens[start].text in ("public", "private", "protected"):
			start = i + 1
		elif text == ";":
			statements.append(tokens[start:i])
			start = i + 1
		elif tokens[i].kind == "symbol" and text in CLOSING:
			end = find_end(tokens, i)
			if text == "{" and is_function(tokens[start:i]) and not is_initializer(tokens[start:i]):
				statements.append(tokens[start:end + 1])
				start = end + 1
			elif i == start + 1 and tokens[start].text in CLASS_PROTOTYPES + DECL_PROTOTYPES:
				start = end + 1			# some have no semicolon
			i = end
		i += 1
	if start < len(tokens):
		raise ReadError(tokens[start].line, "this can't find the end of the declaration")
	return statements


def is_initializer(tokens):
	"""Returns True if the { after these tokens belongs to a member in the initializer list of a constructor."""
	i = 0
	while i < len(tokens):
		if tokens[i].text == ":":
			return tokens[-1].kind == "word" or tokens[-1].text == ">"
		i = find_end(tokens, i) + 1 if tokens[i].kind == "symbol" and tokens[i].text in CLOSING else i + 1
	return False


def is_function(declaration):
	"""Returns True for functions, and for macros that look like one."""
	depth = 0
	i = 0
	while i < len(declaration):
		text = declaration[i].text
		if text == "operator":
			return True
		if text == "<":
			depth += 1
		elif text == ">":
			depth -= 1
		elif not depth:
			if text in ("=", "{"):
				return False
			if text == "[":
				i = find_end(declaration, i)
			elif text == "(":
				return declaration[i + 1].text not in ("*", "&")
		i += 1
	return False


def find_variables(declaration):
	"""Returns the part of a declaration that is about variables, or an empty list if it has none."""
	if not declaration or declaration[0].text in NO_VARIABLE or is_function(declaration):
		return []
	for token in declaration:
		if token.text == "static":
			return []
		if token.text in ("=", "{"):
			break
	if declaration[0].text in TYPE_WORDS:
		for i, token in enumerate(declaration):
			if token.text == "{":
				rest = declaration[find_end(declaration, i) + 1:]
				if not rest and i == 1 and declaration[0].text != "enum":
					raise ReadError(token.line, f"this can't describe the variables in a {declaration[0].text} without a name")
				return rest
		if len(declaration) == 2:
			return []			# only mentions the type
	return declaration


def read_members(tokens, comments, saves, used):
	"""Reads the variables of a class from the tokens between its brackets, all of them if it saves them."""
	members = []
	keys = set()
	check_directives(tokens, "a class")
	for statement in split_statements(tokens):
		marks = {}
		i = 0
		while i < len(statement) and statement[i].text in MEMBER_MARKS:
			mark = statement[i]
			if mark.text in marks:
				raise ReadError(mark.line, f"{mark.text} is there twice")
			marks[mark.text] = (mark, [])
			i += 1
			if mark.text != "NOT_SAVED" or saves:
				used.add(id(mark))
			if mark.text not in ("SCRIPT_VAR", "NOT_SAVED"):
				if i == len(statement) or statement[i].text != "(":
					raise ReadError(mark.line, f"{mark.text} needs parameters")
				end = find_end(statement, i)
				marks[mark.text] = (mark, split(statement[i + 1:end]))
				i = end + 1
		saved = saves and "NOT_SAVED" not in marks
		if not marks and not saved:
			continue

		if list(marks) == ["NOT_SAVED"] and not is_function(statement[i:]):
			continue			# can be something that this can't read
		try:
			variables = find_variables(statement[i:])
			names = variable_names(variables, statement[i]) if variables else []
		except ReadError as error:
			if marks:
				raise
			raise ReadError(error.line, f"{error}. NOT_SAVED leaves it out of savegames")
		if not names:
			if marks:
				mark = next(iter(marks.values()))[0]
				raise ReadError(mark.line, f"{mark.text} has to be in front of a variable")
			continue

		key = None
		key_marks = [marks[text] for text in KEY_MARKS if text in marks]
		if key_marks:
			mark, args = key_marks[0]
			if len(key_marks) > 1 or len(names) > 1:
				raise ReadError(mark.line, "a key belongs to one variable, and a variable can only have one")
			if len(args) != KEY_MARKS[mark.text] or not all(args):
				raise ReadError(mark.line, f"{mark.text} needs {KEY_MARKS[mark.text]} parameters")
			if len(args[0]) != 1 or args[0][0].kind != "string":
				raise ReadError(mark.line, "the name of a key has to be a text in quotes")
			if args[0][0].text.lower() in keys:
				raise ReadError(mark.line, f"the class has two variables for the key {args[0][0].text}")
			keys.add(args[0][0].text.lower())
			description = comments.get(statement[-1].line)
			if not description:
				raise ReadError(statement[-1].line, f"the key {args[0][0].text} needs a comment behind the variable, which the editor shows as its description")
			key = Key(mark, [" ".join(token.text for token in arg) for arg in args], description)

		for name in names:
			member = Member(name.text, name.text, name.line)
			member.in_scripts = "SCRIPT_VAR" in marks
			member.saved = saved
			member.key = key
			if member.in_scripts or member.saved or member.key:
				members.append(member)
			if "SCRIPT_VARS_INSIDE" not in marks:
				continue
			mark, args = marks["SCRIPT_VARS_INSIDE"]
			for part in args:
				if len(part) != 1 or part[0].kind != "word":
					raise ReadError(mark.line, f"{mark.text} needs a list of names")
				member = Member(part[0].text, f"{name.text}.{part[0].text}", part[0].line)
				member.in_scripts = True
				members.append(member)
	return members


def read_values(tokens, mark, used):
	"""Reads the values of an enum from the tokens between its brackets."""
	values = []
	check_directives(tokens, "an enum")
	for part in split(tokens):
		hidden = False
		if part and part[0].text in VALUE_MARKS:
			used.add(id(part[0]))
			hidden = True
			if mark == "KEY_ENUM":
				raise ReadError(part[0].line, f"{part[0].text} has no effect in an enum with KEY_ENUM")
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
	comments = {}
	tokens = tokenize(text, comments)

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

		saves = mark is not None and mark.text == "SAVE_MEMBERS"
		type = Type(type_name(tokens, start, body, end, is_typedef), mark.text if mark and not saves else None, tokens[start].line)
		if tokens[start].text == "enum":
			type.members = read_values(inner, type.mark, used)
			if not type.members:
				raise ReadError(type.line, f"{type.name} has no values")
		else:
			prototypes = [token.text for token in inner if token.text in CLASS_PROTOTYPES + DECL_PROTOTYPES]
			type.is_entity = any(text in CLASS_PROTOTYPES for text in prototypes)
			if saves and not type.is_entity:
				raise ReadError(mark.line, "SAVE_MEMBERS only works for classes with CLASS_PROTOTYPE")
			type.members = read_members(inner, comments, saves, used)
			if not mark and not prototypes and any(member.in_scripts for member in type.members):
				raise ReadError(type.line, f"{type.name} has variables for scripts, but neither SCRIPT_TYPE, CLASS_PROTOTYPE nor DECL_PROTOTYPE")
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


def write_choices(out, type):
	"""Writes the values of an enum as texts for keys."""
	words = [value.name.lower().split("_") for value in type.members]
	start = 0
	while all(len(name) > start + 1 and name[start] == words[0][start] for name in words):
		start += 1
	names = ["_".join(name[start:]) for name in words]
	out.add("", "template<>", f"struct idTypeChoices< {type.name} > {{")
	out.add("\tstatic constexpr bool isMarked = true;")
	out.add(f"\tstatic constexpr const char *options = \"{';'.join(names)}\";", "\tstatic constexpr enumValue_t values[] = {")
	for name, value in zip(names, type.members):
		out.add_for(type.header, value.line, f"\t\t{{ \"{name}\", static_cast<int>( {type.name}::{value.path} ) }},")
	out.end_header()
	out.add("\t\t{ NULL, 0 }", "\t};", "};")


def write_key(out, type, member):
	key = member.key
	name, default = key.args[:2]
	member_type = f"decltype( TYPE_FAKE_OBJECT->{member.path} )"
	field_type = f"Type_GetFieldType< {member_type} >()"
	options = f"idTypeChoices< {member_type} >::options"
	limits = "0.0f, 0.0f"
	if key.mark.text == "KEY_RANGE":
		limits = ", ".join(key.args[2:])
	elif key.mark.text == "KEY_OPTIONS":
		field_type, default, options = key.args[1:]
	description = key.description.replace("\\", "\\\\").replace('"', '\\"')
	out.add_for(type.header, key.mark.line, f"\t{{ {name}, {field_type}, {default}, \"{description}\", {options}, {limits}, std::is_same_v< {member_type}, idStrList > }},")


def write_class(out, type):
	base = "idClass" if type.is_entity else type.name
	flag = "TYPE_SCRIPT" if type.mark else "TYPE_ENTITY" if type.is_entity else "TYPE_KEYS"
	functions = f"Type_GetFunctions< {type.name} >()" if type.mark else "NULL"
	keys = [member for member in type.members if member.key]
	out.add("")
	out.add("template<>", f"struct idTypeMembers< {type.name} > {{")
	out.add(f"\ttypedef {type.name} type_t;", f"\ttypedef {base} base_t;")
	if keys:
		out.add("\tstatic const fieldDef_t keys[];")
	out.add("\tstatic const typeMember_t list[];", "};")
	if keys:
		out.add(f"const fieldDef_t idTypeMembers< {type.name} >::keys[] = {{")
		for member in keys:
			write_key(out, type, member)
		out.end_header()
		out.add("};")
	out.add(f"const typeMember_t idTypeMembers< {type.name} >::list[] = {{")
	for member in type.members:
		in_scripts = "true" if member.in_scripts else "false"
		key = f"&keys[ {keys.index(member)} ]" if member.key else "NULL"
		saved = f"TYPE_SAVED( {member.path} )" if member.saved else "NULL"
		out.add_for(type.header, member.line, f"\tTYPE_MEMBER( {member.name}, {member.path}, {in_scripts}, {key}, {saved} ),")
	out.end_header()
	out.add("\t{ NULL, MEMBER_OTHER, 0, false, NULL, NULL, NULL }", "};")
	out.add(f"static idTypeDescription type_{type.name}( \"{type.name}\", {flag}, idTypeMembers< {type.name} >::list, {functions} );")


def write_source(types, module, output):
	out = Writer(output)
	out.add("// generated by sys/cmake/reflect.py from the marks in the headers", "")
	out.add('#include "sys/platform.h"', '#include "idlib/Reflection.h"')
	if module == "game":
		out.add('#include "Entity.h"', '#include "Game_local.h"', '#include "gamesys/SavedTypes.h"')
	for header in sorted({type.header for type in types}):
		out.add(f"#include {quote(header.as_posix())}")
	types = sorted(types, key=lambda type: type.name)
	for type in types:
		if type.mark == "KEY_ENUM":
			write_choices(out, type)
	for type in types:
		if type.mark == "KEY_ENUM":
			continue
		if type.mark in ENUM_MARKS:
			write_enum(out, type)
		else:
			write_class(out, type)
	return "\n".join(out.lines) + "\n"


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
	parser.add_argument("--files", required=True, type=Path, help="text file with the headers and source files to read, one in each line")
	parser.add_argument("--module", choices=("engine", "game"), default="game", help="the engine only has its own decls, and a game library everything else")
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

	types = [type for type in types if type.mark == "KEY_ENUM" or type.is_in_engine() == (args.module == "engine")]
	source = write_source(types, args.module, args.output)
	if not args.output.exists() or args.output.read_text(encoding="utf-8") != source:
		args.output.parent.mkdir(parents=True, exist_ok=True)
		args.output.write_text(source, encoding="utf-8")
	return 0


if __name__ == "__main__":
	sys.exit(main())
