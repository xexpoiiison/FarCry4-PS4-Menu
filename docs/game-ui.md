# Drawing the menu in the game's own UI

Far Cry 4 draws its menus with FIRE UI, which runs `.feu` movies on an Adobe Flash Lite
engine. The goal is a renderer that draws this menu with those movies, so it looks like part
of the game.

## What is ready

- The menu engine builds a plain `MenuView` (`menu_build_view`): title, path, rows, selection
  and help text. The theme comes separately as a `MenuTheme`. A renderer only has to draw
  those, so a new renderer needs no change to the menu logic.
- `render_frame(state, theme)` is called every controller poll. `state->revision` goes up
  whenever something on screen changed, so the renderer redraws only then.
- The UI entry points are in [addresses.md](addresses.md#ui-for-the-flash-renderer).

## What is missing

The eboot holds the engine but not the movies. To draw rows we need, from the game's data
archives:

1. A movie to load (a `CPathID`): the debug menu's movie is the best start, since it already
   draws a scrolling list.
2. The symbol names inside it: the list, row and text elements, and the fields the data
   provider fills (see the item fill at `0xEBE100`).

There are two ways to get these:

- **Dump the game data.** Extract the `.dat`/`.fat` archives from the PS4 game folder and
  search for `.feu` files. This is the quickest way.
- **Probe on the console.** A small plugin hooks `UILoadMovie` and `UICreateElement` and logs
  every path and symbol to klog while you move through the game's menus.

## Plan once the names are known

1. Create a UI player at start-up with `UICreatePlayer`, and load the list movie into it.
2. On each change, write the rows through the UI data functions: one object per row with
   label, value and state fields, then the selection and help text.
3. Apply the theme: the accent color, opacity, position and scale come from `MenuTheme`.
4. Keep the notification renderer as a fallback if the movie fails to load.
