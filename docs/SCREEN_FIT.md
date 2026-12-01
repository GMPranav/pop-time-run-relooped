# Screen fit: the game on other screen shapes

The game was made for a tall 9:16 screen (a 640 x 1136 box). With the screen fit on (the default; `ScreenFit` in `config.ini`, **Fill the window** in the
launcher), the 3D scene fills the window and the menus are placed on it by the rules below. The code is mainly `src/render/renderer/renderer_screenfit.cpp`.

## The area that is used

The whole window, but never wider than **16:9**; a wider window gets black bars at the sides. Taller screens, such as modern phones, are used completely.

## Nothing is stretched

* Elements are moved, never scaled unevenly. The 3D scene, the menu layers and the full-screen backgrounds use the same scale in both directions.
* Pages and popups keep the width of the original box, so that what the game parks beside the screen stays hidden.

## Where the always-visible elements go

This applies to the HUD layers (`GamePage`, `CommonLayer`, `TopPopuplayer`). An element is placed according to where it sits in the original box:

| Position in the box | Vertically | Horizontally |
| :--- | :--- | :--- |
| near the top | pinned to the top edge | |
| near the bottom | pinned to the bottom edge | |
| near the left or right side | | pinned to that edge |
| elsewhere | stays | stays |

The parts of one element (an icon and its label, for example) move together. In numbers: "near" starts at 0.44 to 0.50 of half the height, and at 0.45 to 0.52
of half the width.

## The results, and the special cases

* **Main menu:** the side menu tab is at the left edge, *Endless Run* and *Weekly Hunt* at the right edge, and the three bottom buttons stay centred at the
  bottom.
* **Top bar:** the gem and orb counts and their shadow move together to the top right corner.
* **In a run:** pause top left, quest text top centre, orb counter top right, rewind dial bottom left.
* **Popups** are anchored to the bottom edge, where their panel ends on the original screen. All their parts and their slide-in animation move together.
  A dialog in the middle of the screen stays in the middle.
* **Side menu:** the whole panel moves to the left edge, with its touches and button effects. The rest of that layer stays inside the box.
* **Quest complete / failed:** the backdrop is a flat picture. It is moved, and if needed zoomed, until it covers the window; if that is not possible, the
  uncovered part fades to black.
* **Dimming** behind popups covers the whole window.
* **Weekly Hunt button:** drawn slightly lower than the others of its column.
* **Quest map:** the Back button goes to the bottom left corner, and the map's sideways bend is scaled so that it looks as on the original screen
  (`bend_quest_map_vertex`, and the quest map shaders in `gl_shaders.cpp`).
* **Credits:** the Back button goes to the bottom left corner too.
* **Shop:** its mist and glow are clipped to the box, and the 3D models and click effects of popup pages move down with the popup.

Touches are converted back by the same rules (`Renderer_HudTouchPos`), so a button is pressed where it is drawn.

## Testing a layout

* `--window WxH` runs the game in a window of any shape, for example `--window 1080x2400` for a tall phone.
* `--taps frame:x:y,...` and `--shots a,b,...` tap the screen and save screenshots at given frames.
* With the developer diagnostics on ([LOGGING.md](LOGGING.md)): `TIMERUN_LIST_HUD=1`, `TIMERUN_LIST_LAYERS=1` and `TIMERUN_LIST_HUDFX=1` list what is
  placed where.
