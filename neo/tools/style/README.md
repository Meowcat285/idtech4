# Editor style

The look of the editor and the project launcher. It's similar to id Software's
[idStudio](https://idstudio.idsoftware.com/): grey panels, dark lists, light fields, small spacing and orange for what is
selected. The colors, icons and code are our own.

`idEditorStyle::Apply( app )` turns it on, before the first widget is created. After that, normal Qt widgets have the
look, with no style sheets. To see all of them, open *View > Style Gallery* in the editor.

| What | Use |
|---|---|
| A color | `idEditorStyle::Color( COLOR_ACCENT )`. All colors are in one table at the top of `EditorStyle.cpp` |
| An icon | `idEditorStyle::Icon( ICON_SAVE )`. They are drawn by code, so a new one is a few lines in `idEditorIconEngine::AddLines` |
| A search field | `CreateSearchField( "Search assets" )` |
| Names and values of properties | `idPropertyForm` and its `AddProperty`, which draws the dotted line to the value. `SetModified( true )` on the label it returns makes the name orange |
| The main button of a window | `QPushButton::setDefault( true )` |

The style is a `QProxyStyle` on top of Qt's Fusion style, so it looks the same on Windows, Linux and macOS. The font is the
system's. The system also draws title bars, and on macOS the menus and file dialogs. They are dark with Qt 6.8 or newer.
