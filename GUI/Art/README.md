# Device icons

Each device's icon is an SVG beside the XPM made from it
(`Plugins/Devices/<Name>Plugin/SpiralIcon.svg`, or `<Name>Icon.svg` for the
devices built into libspiralcore). It is drawn in 36 px units: a base shape
from this directory, `spiral-base.svg` (the spiral from `spiral.svg` and a
badge) or `gear-base.svg` (the orange wheel), then the device's own glyph.

Each icon is rendered at two sizes: 36 px for the toolbar XPM, blended over
the toolbar grey, and 44 px with its transparency for a collapsed device on
the canvas, all collected in `CollapsedIcons.inc`. Both sizes are also kept as
PNGs with their transparency, in `icons`. All of these are committed, so
building needs no extra tools. After editing an SVG, render them again:

    make icons

This needs xsltproc, rsvg-convert and ImageMagick, which configure looks for
(macOS: `brew install librsvg imagemagick`; Debian: `apt install xsltproc
librsvg2-bin imagemagick`).

`make install` puts every icon in `share/spiralsynthmodular/icons/hicolor`,
laid out like an icon theme: `scalable/devices/<Name>Plugin.svg`, with the base
shape drawn in by `icon.awk` so the file stands alone, and the PNGs in
`36x36/devices` and `44x44/devices`. Keep `<use>`, nested
`<svg>` and anything else FLTK's SVG reader skips out of the drawings.
