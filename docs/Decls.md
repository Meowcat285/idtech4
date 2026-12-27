# Decls

Decls are the definitions in the text files of a project: entity definitions, sounds, skins, particles, effects,
models, articulated figures, tables, [materials](./Materials.md), [environments](./Environments.md), and the types that
a game adds in its scripts. They use the same format, except for materials without a `model`.

Put each decl in a file of its own, with the same name. The engine also reads files with several decls.

## Format

```
particle steam {
	depthHack 0

	stage "cloud" {
		count 20
		material textures/particles/steam
		time 1.5
		size 4 to 16
	}
}
```

- A decl starts with its type and name. The type can be left out in files that only hold one type, like `.sndshd`.
- Each line has a key, and the rest of the line is its value. A value only needs quotes if it has a brace, a comment
  sign or spaces at its ends. Keys can have quotes too.
- A block has a type, usually a name, and its own keys in braces. Blocks can hold more blocks, and their order counts.
- A key that is a list is repeated, with one entry per line.
- Comments start with `//` or stand between `/*` and `*/`.

The console warns with the file and line about keys and blocks that the type doesn't have, and about keys that are
there twice. Entity definitions can have any key, because scripts can read them.

`listFields <type>` lists the keys and blocks of a type, for example `listFields particle` and then
`listFields particle stage` for the keys in its `stage` blocks. The names of types are in the output of `listDecls`.

`reloadDecls` reads the files that changed, are new or were deleted while the game runs.

The [editor](../neo/tools/editor/README.md#decl-editor) shows the same keys as a form, with their descriptions and defaults.

## Types of a game

A script class that inherits from `idDecl` is a new type. [Scripting.md](./Scripting.md#decl-types) describes how to
make one. Its decls are in `.decl` files in `decls/`, in any folders below it.
