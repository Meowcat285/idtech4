# GUIs

GUIs are written in their own small language, in `.gui` files. The engine uses them for menus, the HUD and screens in
the game world, such as a panel that opens a door.

This page covers the basics, screens in the world, and how to make fullscreen GUIs that fit every aspect ratio. It
isn't a full reference of the language. For that, see:

- [Doom 3 GUIs](https://iddevnet.dhewm3.org/doom3/guis.html) on iddevnet, an introduction by id Software
- [GUI scripting](https://modwiki.dhewm3.org/GUI_scripting) on ModWiki
- [GUI Scripting Language](https://wiki.thedarkmod.com/index.php?title=GUI_Scripting_Language) in the wiki of The Dark
  Mod. It's the most complete one, but some of it only applies to that game

They were written for _Doom 3_, so the files they mention aren't part of this engine. For working examples, see
[`base/guis/mainmenu.gui`](../base/guis/mainmenu.gui) and the
[HUD of the sample project](../samples/relay/content/guis/hud.gui).

GUIs of a project go into `content/guis/`. Its [project file](./Projects.md#the-project-file) sets the main menu, and
its [player](./Projects.md#the-player) sets the HUD.

The engine shows `guis/netmenu.gui` while it connects to a server, if the project has one. `gui::status` is the text to
show, and the command `abort` cancels the connection. Without this file the engine uses its own message box,
[`base/guis/msg.gui`](../base/guis/msg.gui).

## Testing a GUI

`testGUI guis/mygui.gui` in the [console](../Configuration.md#the-console) shows a GUI, and `Esc` closes it. After
changing the file, `reloadGuis` loads it again without restarting the engine.

The examples below use `gui/grid1` and `gui/grid2`, two transparent grids that don't come with the engine. Use your own
textures in their place. A texture only repeats if it has a material. Without one, the engine uses the image file
directly and shows it once:

```
gui/grid1 {
	{
		blend	blend
		map		gui/grid1.tga
		colored
	}
}
```

## Coordinates

Every GUI is laid out on a grid of 640x480 **virtual pixels**, whatever the resolution of the screen. `(0, 0)` is the
upper left corner and `(640, 480)` the lower right one. This doesn't make GUIs look coarse: images, lines and fonts are
drawn at the real resolution, and coordinates can have decimals, like `20.5, 54.321`. On screens that aren't 4:3, there
is [more space](#fullscreen-guis-and-the-shape-of-the-screen) around this area.

A GUI is made of `windowDef` blocks inside each other. `rect x, y, width, height` sets the position and size of one,
relative to the `windowDef` around it.

```c++
// the outer windowDef is always called Desktop.
// all other windowDefs of this .gui file must be within the Desktop.
windowDef Desktop {
    rect 0, 0, 640, 480 // this windowDef fills the whole screen
    backcolor 0.5, 0.5, 0.5, 1 // grey background
    background "gui/grid1" // a simple 2x2 grid texture, resolution 64x64 pixels
    // repeat the texture based on its size and the Desktop size (640x480)
    // => it's repeated 10 times to the right and 7.5 times (480/64) down
    naturalmatscale 1
    
    windowDef Outer {
        // this windowDef starts at virtual pixel coordinate (20, 30)
        // with a size of 300x300 virtual pixels
        rect 20, 30, 300, 300
        backcolor 0, 0, 1, 0.5 // half-translucent blue background
        
        windowDef Inner {
            // this windowDef starts at (global) virtual coordinates (25, 35)
            // (because it's contained in and thus placed relative to Outer)
            // width: 60 virtual pixels, height: 80 virtual pixels
            rect 5, 5, 60, 80
            backcolor 1, 0, 0, 1 // solid red background
        }
    }
}
```

![The example at 1024x768](img/d3gui-example-4_3.png)

On this page, *screen* means the window of the engine if it isn't in fullscreen.

## Screens in the game world

A material with `guiSurf entity` shows the GUI of the entity it's on. Put it on one face of a brush that belongs to an
entity, for example a `func_static`, and set the entity's `gui` key to the file, such as `guis/panel.gui`. An entity can
have up to three GUIs: `guiSurf entity2` and `entity3` show the ones in the keys `gui2` and `gui3`.

The texture coordinates of the face decide which part of the GUI it shows. From 0 to 1 in both directions is the whole
640x480 area, so a face that isn't 4:3 would stretch it.

To avoid that, use only a part of the area that has the shape of the face, and scale the texture so that this part
covers it:

| Shape of the face | `rect` of the Desktop | Scale the texture by |
| --- | --- | --- |
| 1:2 | `0, 0, 240, 480` | 640/240 horizontally |
| 2:3 | `0, 0, 320, 480` | 640/320 horizontally |
| 16:9 | `0, 0, 640, 360` | 480/360 vertically |

The scale is relative to a texture that fits the face exactly once. For faces narrower than 4:3, keep the height of 480
and reduce the width. For wider ones, keep the width of 640 and reduce the height.

## Fullscreen GUIs and the shape of the screen

A virtual pixel is always square, so nothing in a GUI is stretched. Screens that aren't 4:3 have more of them than
640x480:

| Screen | Size in virtual pixels |
| --- | --- |
| 4:3 | 640x480 |
| 16:9 | about 853x480 |
| 21:9 | 1120x480 |
| 9:16 (upright) | about 640x1138 |

You still write every `rect` as if the screen were 4:3. The Desktop then grows to fill the whole screen, and everything
in it stays in the middle unless it has an anchor. Without any anchors, the GUI looks as it does in 4:3, with empty space
around it.

### Anchors

`anchorx` and `anchory` set which edge of the surrounding `windowDef` something keeps its distance to:

| `anchorx` | `anchory` | |
| --- | --- | --- |
| `left` | `top` | keeps its distance to that edge |
| `center` | `center` | stays in the middle (default) |
| `right` | `bottom` | keeps its distance to that edge |
| `stretch` | `stretch` | keeps its distance to both edges and grows with the space between them |

```c++
windowDef Desktop {
    rect 0, 0, 640, 480
    backcolor 0.12, 0.14, 0.18, 1

    windowDef TopBar {
        // as wide as the screen, minus 20 on both sides
        rect 20, 20, 600, 40
        anchorx stretch
        anchory top
        backcolor 0.25, 0.3, 0.4, 1

        windowDef Score {
            // stays at the right end of the bar
            rect 480, 0, 110, 40
            anchorx right
            text "Score: 1200"
            textscale 0.35
            textalign 2
            textaligny 8
        }
    }

    windowDef Health {
        rect 20, 400, 120, 60
        anchorx left
        anchory bottom
        backcolor 0.6, 0.15, 0.15, 1
        text "Health"
        textscale 0.35
    }

    windowDef Ammo {
        rect 500, 400, 120, 60
        anchorx right
        anchory bottom
        backcolor 0.65, 0.5, 0.1, 1
        text "Ammo"
        textscale 0.35
    }

    windowDef Message {
        // no anchor, so it stays in the middle
        rect 220, 190, 200, 100
        backcolor 0.2, 0.45, 0.3, 1
        text "Message"
        textscale 0.35
    }
}
```

In 4:3, 16:9 and on an upright screen:

![The example in 4:3](img/gui-anchors-4_3.png)

![The example in 16:9](img/gui-anchors-16_9.png)

![The example on an upright screen](img/gui-anchors-upright.png)

An anchor is relative to the `windowDef` around it. If that one doesn't grow, the anchors of everything in it do nothing.
To place something at the edge of the screen, either put it directly into the Desktop, or make every `windowDef` around
it `stretch`.

[Screens in the game world](#screens-in-the-game-world) are always 640x480, so anchors change nothing there.

### Backgrounds

A background image that covers the screen needs `anchorx stretch` and `anchory stretch`. It would then be stretched along
with its `windowDef`. `matcover 1` prevents that: the image keeps its shape, covers the whole `windowDef`, and is cut off
at the edges where it doesn't fit.

```c++
    windowDef Background {
        rect 0, 0, 640, 480
        anchorx stretch
        anchory stretch
        background "textures/gui/my_background"
        matcover 1
    }
```

For a texture that repeats, use [`naturalmatscale 1`](#repeating-a-texture) instead.

## Printing to the console

`set "print"` in an event handler, such as `onAction` or `onActivate`, prints its arguments to the console and to
`dhewm3log.txt`. It takes any number of texts, numbers, variables and properties.

```c++
windowDef Desktop {
    rect       0, 0, 640, 480
    menugui    1
    backcolor 0.5, 0.5, 0.5, 1
    
    windowDef BlueRect {
        // always 20 virtual pixels from the edges of the screen
        rect       20, 20, 600, 440
        anchorx    stretch
        anchory    stretch
        backcolor  0, 0, 1, 1
    }

    windowDef Button {
        rect 100, 50, 200, 50
        backcolor  1, 0, 0, 1
        text "Click me!"

        onAction {
            set "print" "Just some string, now a number:" 42 "blue rect:" "$BlueRect::rect"
                "my color:" "$backcolor";
        }
    }
}
```

Clicking the button prints something like this:

`GUI debug: Just some string, now a number: 42 blue rect: 20 20 600 440 my color: 0.5 0.5 0.5 1`

## Repeating a texture

This needs a texture with a [material](#testing-a-gui).

`naturalmatscale 1` repeats a texture at its own size. A texture of 64x32 in a `windowDef` of 320x160 is repeated 5 times
in each direction.

`matscalex` and `matscaley` set how often it's repeated. Without `naturalmatscale`, a value of 2 repeats it twice,
however large the `windowDef` is. With `naturalmatscale 1`, the values multiply: with both set to 2, the texture above is
repeated 10 times in each direction, at half its size.
