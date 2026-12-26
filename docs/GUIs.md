# GUIs

GUIs are written in their own small language, in `.gui` files. The engine uses them for menus, the HUD and screens in
the game world, such as a panel that opens a door.

This page covers the basics, screens in the world, and how to make fullscreen GUIs that work with every aspect ratio. It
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
drawn at the real resolution, and coordinates can have decimals, like `20.5, 54.321`.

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

Without further settings, a fullscreen GUI is stretched over the whole screen. On a wide screen, the example above looks
like this. The blue area should be a square:

![The example, stretched to 16:9](img/d3gui-example-16_9.png)

There are two ways to avoid that: black bars, or [anchors](#anchors) that place parts of the GUI relative to the edges
of the screen.

### Black bars around menus

Fullscreen menus, which are GUIs with `menugui 1` in their Desktop, are shown in 4:3 with black bars on the sides, or
above and below on tall screens. `r_scaleMenusTo43 0` turns that off for all menus.

![The example with black bars](img/d3gui-example-16_9-letterbox.png)

`testGUI` doesn't show the bars.

Other fullscreen GUIs, like the HUD, are stretched, because effects such as a red tint have to cover the whole screen.

`scaleto43` in the Desktop of a GUI overrides this: `scaleto43 1` keeps any fullscreen GUI in 4:3, and `scaleto43 0`
stretches a menu. C++ code can do the same, as `neo/game/Player.cpp` does for the cursor:

```c++
 idUserInterface* ui = ...; // wherever it comes from in your code
 ui->SetStateBool("scaleto43", true);
 ui->StateChanged(gameLocal.time);
```

This only works for `scaleto43`, not for other settings of a `windowDef`. If the GUI is stored in savegames, do it again
after loading one.

## Anchors

`cstAnchor` ties a `windowDef` to a point or an edge of the screen and keeps it from being stretched. Anchors come from
[CstDoom3](https://www.moddb.com/mods/cstdoom3), and dhewm3 made them work in menus with buttons too.

To use them:

- Create `content/guis/_cst_anchor.pd` in your project with the definitions below, because the engine doesn't come with
  that file. Include it at the top of your GUI with `#include "guis/_cst_anchor.pd"`.
- Set `scaleto43 0` in the Desktop, so that there are no black bars.
- Set `cstAnchor` only in direct children of the Desktop, not in the Desktop itself. Everything inside them, such as
  buttons and lists, follows the same anchor.

```c
// don't anchor to anything, stretch over whole screen
// (the default, you probably won't set this explicitly)
#define CST_ANCHOR_NONE				-1

// anchor to top left corner, scale to 4:3
#define CST_ANCHOR_TOP_LEFT			0
// anchor to top center, scale to 4:3
#define CST_ANCHOR_TOP_CENTER		1
// anchor to top right corner, scale to 4:3
#define CST_ANCHOR_TOP_RIGHT		2

// anchor to the center of the left window border, scale to 4:3
#define CST_ANCHOR_CENTER_LEFT		3

// anchor to the center of the screen, scale to 4:3
// (if used with "rect 0, 0, 640, 480", that will always touch
//  either the left/right or upper/lower window borders,
//  depending on the aspect ratio of the current resolution)
#define CST_ANCHOR_CENTER_CENTER	4

// anchor to the center of the right window border, scale to 4:3
#define CST_ANCHOR_CENTER_RIGHT		5

// anchor to bottom left corner, scale to 4:3
#define CST_ANCHOR_BOTTOM_LEFT		6
// anchor to bottom center, scale to 4:3
#define CST_ANCHOR_BOTTOM_CENTER	7
// anchor to bottom right corner, scale to 4:3
#define CST_ANCHOR_BOTTOM_RIGHT		8

// anchor to the top of the screen, stretch over whole width
#define CST_ANCHOR_TOP				9
// anchor to the vertical center of the screen, stretch over whole width
#define CST_ANCHOR_VCENTER			10
// anchor to the bottom of the screen, stretch over whole width
#define CST_ANCHOR_BOTTOM			11

// anchor to the left border of the screen, stretch over whole height
#define CST_ANCHOR_LEFT				12
// anchor to the horizontal center of the screen, stretch over whole height
#define CST_ANCHOR_HCENTER			13
// anchor to the right border of the screen, stretch over whole height
#define CST_ANCHOR_RIGHT			14
```

"Scale to 4:3" means that a `windowDef` of 640x480 virtual pixels keeps the shape of a 4:3 screen and is as large as
fits. On a 4:3 screen it covers everything, whatever the anchor.

You still place things in the 640x480 area. For a rectangle of 100x50 in the middle of the right edge, use
`rect 540, 215, 100, 50` with `CST_ANCHOR_CENTER_RIGHT`: 540 is 640 - 100, and 215 is 480/2 - 50/2.

`cst_hudAdjustAspect 0` turns all anchors off. Anchored windowDefs are then stretched like any others.

### Anchors that keep the shape

```c++
// this include is needed for the CST_ANCHOR_* constants
#include "guis/_cst_anchor.pd"
windowDef Desktop {
    rect      0, 0, 640, 480
    // no black bars: the Desktop is stretched over the whole screen,
    // so anchored windowDefs can use all of it
    scaleto43  0

    // add a grid background with natural scale
    // to show what is and isn't distorted
    background "gui/grid1"
    naturalmatscale 1

    windowDef AnchoredArea {
        cstAnchor CST_ANCHOR_TOP_LEFT // where to anchor this area
        rect      0, 0, 640, 480      // cover the whole virtual area
        backcolor 0, 0, 1, 1          // blue background
        // again a grid with natural scale
        // (but finer, to tell it apart from the grid of the Desktop)
        background "gui/grid2"
        naturalmatscale 1

        windowDef LRCorner {
            // just a yellow square in the lower right corner
            rect 580, 420, 50, 50
            backcolor 1, 1, 0, 1 // yellow
        }
    }
}
```

On a tall screen, a wide screen and a 4:3 screen, this looks like:

![Top left anchor on a tall screen](img/d3gui-cst-tl-high.png)

![Top left anchor on a wide screen](img/d3gui-cst-tl-wide.png)

![Top left anchor on a 4:3 screen](img/d3gui-cst-tl-43.png)

The grid of the Desktop is stretched, while the blue area keeps its shape and stays at the top left. The yellow square
moves and scales with the blue area around it.

| Anchor | Tall screen | Wide screen |
| --- | --- | --- |
| `CST_ANCHOR_TOP_LEFT` | ![](img/d3gui-cst-tl-high.svg) | ![](img/d3gui-cst-tl-wide.svg) |
| `CST_ANCHOR_TOP_CENTER` | ![](img/d3gui-cst-tl-high.svg) | ![](img/d3gui-cst-tc-wide.svg) |
| `CST_ANCHOR_TOP_RIGHT` | ![](img/d3gui-cst-tl-high.svg) | ![](img/d3gui-cst-tr-wide.svg) |
| `CST_ANCHOR_CENTER_LEFT` | ![](img/d3gui-cst-cl-high.svg) | ![](img/d3gui-cst-tl-wide.svg) |
| `CST_ANCHOR_CENTER_CENTER` | ![](img/d3gui-cst-cl-high.svg) | ![](img/d3gui-cst-tc-wide.svg) |
| `CST_ANCHOR_CENTER_RIGHT` | ![](img/d3gui-cst-cl-high.svg) | ![](img/d3gui-cst-tr-wide.svg) |
| `CST_ANCHOR_BOTTOM_LEFT` | ![](img/d3gui-cst-bl-high.svg) | ![](img/d3gui-cst-tl-wide.svg) |
| `CST_ANCHOR_BOTTOM_CENTER` | ![](img/d3gui-cst-bl-high.svg) | ![](img/d3gui-cst-tc-wide.svg) |
| `CST_ANCHOR_BOTTOM_RIGHT` | ![](img/d3gui-cst-bl-high.svg) | ![](img/d3gui-cst-tr-wide.svg) |

### Anchors that stretch in one direction

`CST_ANCHOR_TOP`, `CST_ANCHOR_VCENTER` and `CST_ANCHOR_BOTTOM` stretch a `windowDef` over the whole width of the screen,
and `CST_ANCHOR_LEFT`, `CST_ANCHOR_HCENTER` and `CST_ANCHOR_RIGHT` over the whole height. The size in the other direction
is the same as with an anchor that keeps the shape.

In this example, the blue area is anchored to the top and stretched. The half transparent yellow one is anchored to the
top left and keeps its shape, for comparison. Where it covers the blue area, it looks green.

```c++
#include "guis/_cst_anchor.pd"
windowDef Desktop {
    scaleto43  0

    rect       0, 0, 640, 480 // cover the whole screen
    backcolor  0.5, 0.5, 0.5, 1 // grey background
    menugui    1 // this is a fullscreen menu
    
    background "gui/grid1" // grid background to show what is and isn't distorted
    naturalmatscale 1 // natural scale so when the windowDef isn't stretched, the grid is square

    windowDef AnchoredArea {
        cstAnchor  CST_ANCHOR_TOP // this area is anchored to the top border of the screen
        rect       0, 0, 640, 480      // cover the whole virtual area
        backcolor  0, 0, 1, 1          // blue background
        background "gui/grid2"  // again a grid (but finer, to easier tell it apart from Desktop grid)
        naturalmatscale 1       // again natural scale

        windowDef LRCorner {
            // yellow square in lower right corner of this area
            // (well, it's square when this windowDef isn't stretched)
            rect 580, 420, 50, 50
            backcolor 1, 1, 0, 1 // yellow
        }
    }

    windowDef AnchoredAreaNotStretched {
        // half-translucent full-sized area anchored to top left corner,
        // its aspect ratio is preserved. will look green on the blue background
        cstAnchor CST_ANCHOR_TOP_LEFT
        rect 0, 0, 640, 480
        backcolor 1, 1, 0, 0.5 // it's half translucent yellow
    }
}
```

![Top anchor on a wide screen](img/d3gui-cst-top-wide.png)
![Top anchor on a tall screen](img/d3gui-cst-top-high.png)
![Top anchor on a taller screen](img/d3gui-cst-top-higher.png)
![Top anchor on a 4:3 screen](img/d3gui-cst-top-43.png)

On wide screens, `CST_ANCHOR_TOP` fills the screen, as if there were no anchor. On tall screens, it does the same as
`CST_ANCHOR_TOP_LEFT`.

With `CST_ANCHOR_VCENTER` for the blue area and `CST_ANCHOR_CENTER_RIGHT` for the yellow one:

![Vertical center anchor on a wide screen](img/d3gui-cst-center-wide.png)
![Vertical center anchor on a tall screen](img/d3gui-cst-center-high.png)

The anchors that stretch vertically work the other way around: they fill tall screens, and on wide ones they do the same
as an anchor that keeps the shape. With `CST_ANCHOR_LEFT` for the blue area and `CST_ANCHOR_BOTTOM_LEFT` for the yellow
one:

![Left anchor on a wide screen](img/d3gui-cst-left-wide.png)
![Left anchor on a tall screen](img/d3gui-cst-left-high.png)

### Moving from one anchor to another

`cstAnchorTo` is the anchor to move to. `cstAnchorFactor` goes from `0.0` to `1.0` and sets how far the `windowDef` has
moved there. When it has reached `1.0`, set `cstAnchor` to the new anchor and `cstAnchorTo` back to `CST_ANCHOR_NONE`,
which is the default and turns this off.

### Going beyond 640x480

`cstNoClipBackground 1` lets a `windowDef` be larger than the one around it without being cut off. That makes it possible
to fill the space beside the 640x480 area: a `windowDef` anchored to the left can use x coordinates above 640, and one
anchored to the right can use negative ones. It doesn't work for the Desktop.

Use it only for backgrounds and other things that can't be clicked, together with `noevents 1`. The position of the
mouse cursor is wrong in such a `windowDef`.

### Variables for the size of the screen

In GUIs with `menugui 1`, the engine sets these variables when the GUI opens and when the size of the screen changes:

| Variable | |
| --- | --- |
| `gui::cstAspectRatio` | width divided by height, for example 1.7777 for 16:9 |
| `gui::cstWidth` | width of the screen in virtual pixels that aren't stretched. At least `640`, more on wide screens |
| `gui::cstHeight` | the same for the height. At least `480`, more on tall screens |
| `gui::cstHorPad` | space on the left and right of a centered 640x480 area, `0` on tall screens |
| `gui::cstVertPad` | space above and below a centered 640x480 area, `0` on wide screens |

A `rect` that uses them follows along. This GUI fills any screen with a texture that
isn't stretched:

```c++
#include "guis/_cst_anchor.pd"
windowDef Desktop {
    rect       0, 0, 640, 480 // cover the whole screen
    scaleto43  0             // no letterboxing
    backcolor  0, 0, 0, 1    // black, or whatever
    menugui    1

    windowDef BackGround {
        cstAnchor  CST_ANCHOR_TOP_LEFT
        rect       0, 0, "gui::cstWidth", "gui::cstHeight"
        cstNoClipBackground 1 // so this windowDef can be larger than 640x480
        noevents            1 // needed with cstNoClipBackground

        // set a texture that tiles (repeats endlessly and seamlessly in both directions)
        background "gui/grid1"

        // this makes the texture repeat based on its size (in real pixels)
        // and the windowDefs size (in virtual pixels),
        // preserving the textures aspect ratio
        naturalmatscale 1
    }

    // ... your other windowDefs with buttons and whatever else your GUI needs
}
```

You can also calculate with the variables. If the main part of a menu is centered and has a gray bar at the bottom, this
continues the bar to the edges of the screen. On 4:3 and taller screens, the two windowDefs are invisible because
`gui::cstHorPad` is `0`.

```c++
  windowDef LowerGreyBarLeft {
      cstAnchor CST_ANCHOR_CENTER_LEFT
      // assuming the position is 400 virtual pixels down
      // and it should be 40 virtual pixels high
      rect      0, 400, "gui::cstHorPad", 40

      // in case the screen is so wide that the left bar
      // is wider than 640 virtual pixels
      cstNoClipBackground 1
      // no events with cstNoClipBackground; this is just for optics anyway
      noevents            1
      backcolor 0.6, 0.6, 0.6, 0.2 // or whatever color
  }

  windowDef LowerGreyBarRight {
      cstAnchor CST_ANCHOR_CENTER_RIGHT
      // again, 400 virtual pixels down, 40 virtual pixels wide
      rect      640 - "gui::cstHorPad", 400, "gui::cstHorPad", 40

      cstNoClipBackground 1 // stretch as wide as needed
      noevents            1
      backcolor 0.6, 0.6, 0.6, 0.2 // or whatever color
  }
```

When the variables change while the GUI is open, the engine runs the named event `CstScreenSizeChange`. It doesn't run
when the GUI opens.

```c++
  onNamedEvent CstScreenSizeChange {
      set "print" "Called CstScreenSizeChange - Width:" "gui::cstWidth" "Height:" "gui::cstHeight";
      // and show or hide elements or whatever you want to do here
  }
```

### Making an existing 4:3 menu fit wide screens

- Put everything except the background into one `windowDef` that is anchored to `CST_ANCHOR_CENTER_CENTER`, and extend
  only the background to the edges. If event handlers refer to things by name, moving those breaks the names. Then it's
  easier to anchor each direct child of the Desktop instead.
- If the mouse cursor looks stretched, add an empty anchored `windowDef` as the last one in the Desktop:

```c++
windowDef FakeDesktop {
    rect 0, 0, 640, 480 // full size
    cstAnchor	CST_ANCHOR_CENTER_CENTER // anchored
    // otherwise empty
}
```

## Printing to the console

`set "print"` in an event handler, such as `onAction` or `onActivate`, prints its arguments to the console and to
`dhewm3log.txt`. It takes any number of texts, numbers, variables and properties.

```c++
#include "guis/_cst_anchor.pd"
windowDef Desktop {
    rect       0, 0, 640, 480
    scaleto43  0
    menugui    1
    backcolor 0.5, 0.5, 0.5, 1
    
    windowDef SomethingAnchored {
        // just a blue rect that's always 20 virtual pixels from the borders
        cstAnchor  CST_ANCHOR_TOP_LEFT
        rect       20, 20, "gui::cstWidth" - 40, "gui::cstHeight" - 40
        cstNoClipBackground 1
        noevents   1
        backcolor  0, 0, 1, 1
    }

    windowDef Button {
        cstAnchor  CST_ANCHOR_CENTER_CENTER
        rect 100, 50, 200, 50
        backcolor  1, 0, 0, 1
        text "Click me!"

        onAction {
            set "print" "Just some string, now a number:" 42 "blue rect:" "$SomethingAnchored::rect"
                "aspectratio:" "gui::cstAspectRatio" "my color:" "$backcolor";
        }
    }
}
```

Clicking the button prints something like this:

`GUI debug: Just some string, now a number: 42 blue rect: 20 20 728 440 aspectratio: 1.600000 my color: 0.5 0.5 0.5 1`

## Repeating a texture

This needs a texture with a [material](#testing-a-gui).

`naturalmatscale 1` repeats a texture at its own size. A texture of 64x32 in a `windowDef` of 320x160 is repeated 5 times
in each direction.

`matscalex` and `matscaley` set how often it's repeated. Without `naturalmatscale`, a value of 2 repeats it twice,
however large the `windowDef` is. With `naturalmatscale 1`, the values multiply: with both set to 2, the texture above is
repeated 10 times in each direction, at half its size.
