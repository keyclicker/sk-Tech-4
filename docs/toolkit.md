# The UI toolkit

How plan item 3.2 is built. Background: [editor-research.md](editor-research.md),
decisions 60-65.

One interface, drawn by the GPU, the same in a window and in a web page: areas
that split and join, dense but easy to read, fast, and all of it by keyboard.

```
 editor (3.3)      gallery      another program
        \             |             /
         widgets: button, list, areas, ...       toolkit/
         tree, layout, input, theme, text        toolkit/
         /                               \
 events: sys/sdl, sys/web      pictures: toolkit/webgpu
```

## Modules

- `toolkit/`: a library that uses the C++ library and `stb_truetype`, nothing of
  the engine, the game or the editor. `scripts/check_seam.py` checks it. Doom's
  own GUIs stay in `ui/` and have nothing to do with it.
- `toolkit/webgpu/`: draws on a device and into a pass that somebody else owns.
  For programs without the engine it can open a device and a surface, too.
- `sys/sys_toolkit.h`: a window for such programs, on SDL3 and on a canvas.
- `toolkit/gallery/`: `sktech4-toolkit`, everything there is, to look at.

## Describing

The program describes what there is to see now, from its own data, whenever
something has happened. A widget is a function that answers what the user did:

```cpp
if ( const idKitSection section( ui, "Shadows" ); section ) {
	KitCheckbox( ui, "Cast shadows", light.castsShadows );
	if ( KitNumber( ui, "Radius", light.radius, { .min = 0 } )
		== KIT_EDIT_DONE ) {
		history.AddStep( "change radius" );
	}
}
```

- The toolkit remembers by id only what the program doesn't care about: focus,
  scroll, the text while it is typed, open menus, a drag. An id is made of the
  role, the key and the parent. The key is the label unless given.
- Events are answered one at a time, and the program is asked again until
  nothing changes any more. No picture shows what was true a moment ago, and
  two clicks between two pictures are two clicks.
- An edit is `CHANGING` while it is dragged and `DONE` once: one step of undo.
- A widget of a program is made like those in `KitWidgets.cpp`: open a node, say
  what it looks like, ask `Behave` what the user did.

## The tree

What was described is data: role, label, value, state, rectangle, children.

- The painter draws it, and nothing else. So what is in it is what is shown.
- `idKitTree::ToJson` gives it to a test, an agent or a screen reader later.
- `idKitRobot` finds a widget by labels, `Properties > X`, and sends what a mouse
  and a keyboard would send. Tests and scripts of the gallery use it.

## Layout

Rows and columns. A size is fixed, that of the content, or a share of the rest.
Units go in and whole pixels come out, at any scale: an edge or a line is sharp
at 125 % too. What doesn't fit gets smaller, and its text ends in dots.

Lists, trees and grids describe only the rows that can be seen. The gallery has a
list of 100 000. A tile of a grid can be dragged out of it: the grid says which one
the mouse has taken along and when it was let go, where that is and what it means is
up to the program.

## Keyboard

| Key | |
| --- | --- |
| tab, shift+tab | next, previous widget. A group, like tabs, is one stop |
| arrows | in a group, else to what is there on the screen |
| F6, shift+F6 | next, previous area |
| enter, space | press. In a number: type |
| up, down on a number | step it, with shift finer, with ctrl coarser |
| escape | give up typing, close a menu |
| menu | the context menu of what has the focus |

A widget with `KIT_ANY_BUTTON`, like a view of a scene, hears of every button of
the mouse, and `IsKeyDown` says what is held meanwhile.

A shortcut of the program works wherever the keyboard is, unless the widget
there wants the key.

## Drawing

- One pipeline and one shader. Each box, shadow, letter and image is an instance
  of 48 bytes, with its own clip, so most pictures are a single draw call.
- Letters are drawn by `stb_truetype` into an atlas for each size in use. They
  are fitted to the pixels vertically and keep their shape horizontally, at four
  positions within a pixel.
- Fira Sans Condensed for text, Fira Mono for code, both under the OFL. Latin,
  Cyrillic, Greek, with kerning.
- Colors are mixed gamma encoded, as in the engine. A target has no sRGB format.
- A picture of the engine is an image like any other: `idKitRenderer::SetImage`.
- Nothing runs when nothing happens. `NeedsFrame` says if there is something to
  draw, `NextWake` when there will be, for a tip. So a caret doesn't blink, and
  there are no animations.
- The dense page, 2100 nodes and 10 000 instances: 0.6 ms of the CPU to describe,
  lay out and paint (`sktech4-toolkit --measure`).

## Theme

`kitTheme_t` is plain data: colors by what they are for, sizes, fonts. There is a
dark and a light one, the program switches. A test holds text to a contrast of
4.5 (WCAG AA). What is only true of our look: the corner cut off a header and a
tab, and one accent, the yellow of a warning sign on dark steel.

## Tests

- `tests/toolkit`: layout, input, focus and every widget, without a GPU.
- `toolkit-pictures`: pictures in `tests/toolkit/expected`, with a tolerance for
  other GPUs, skipped without one.
- `web-toolkit`: the gallery in Chromium, used with its mouse, keyboard and
  clipboard.

## Later

- With the editor, when something needs them: text of several lines, expressions
  in numbers, a color wheel, icons of tools, rows of buttons that wrap, areas in a
  window of their own.
- Shortcuts as data, that the user can change and a menu shows by itself.
- The tree for screen readers: AccessKit natively, ARIA in a page.

## Never

- Arabic, Indic scripts and others that need shaping, or text from right to left.
  That is a library as large as this one.
- A markup language, style sheets, retained objects with callbacks.
- The interface of a game. That is what `ui/` is for.
