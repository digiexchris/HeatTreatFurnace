# Layout mockups

How the web page should look at each screen size, for Phase 4.5 of [PLAN.md](../../../PLAN.md). These are design documents: they aren't part of the app, and the readings are made up.

- `index.html`: a viewer. It shows `mock.html` in a frame, with menus for the screen size, furnace state, and light or dark
- `mock.html`: the mockup itself. Open it directly to use your browser's own screen size tools, and choose a state in the address, such as `mock.html#stopped-dark`. Its CSS rearranges it, so opening it on a phone shows the phone layout
- `panel.html`: the front panel (Phase 4.7), at the screen's real 128 by 64 pixels, with a knob and buttons that work. Every screen is shown below it

Open `index.html` in a browser; there's nothing to build or run. Change the mockup first, agree it, then change the app.

| Space available | Arrangement |
|---|---|
| Under 700 px wide | Temperature, state, and Stop on top; one column; menu along the bottom |
| 700 px and up | Menu down the side; hint and progress side by side above the chart |
| 1000 px and up | Controls and progress beside the chart |
| 1200 px and up | The same, with full names in the menu |
| Sideways and under 500 px high | Chart fills the screen; temperature, state, and Stop down the side |

What the page must *do* is described in `bdd/`.
