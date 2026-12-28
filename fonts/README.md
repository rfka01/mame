# Fonts for layout files

Layout files can ask for a font on `<text>` and `<simplecounter>`
components:

    <text string="Ready" font="Carlito" italic="yes" />

MAME looks for the font next to the layout (artwork directory or
archive), then in the font path (`-fontpath`, which includes this
directory by default), then among the installed system fonts.  For some
well-known proprietary fonts a metric-compatible free substitute is
used (Arial → Liberation Sans/Arimo, Times New Roman → Liberation
Serif/Tinos, Courier New → Liberation Mono/Cousine, Calibri → Carlito,
Cambria → Caladea).  If nothing is found, a warning is printed and the
artwork font (`-artwork_font`) is used.

Font files are named after the family without spaces and the style:
`Family-Regular`, `Family-Italic`, `Family-Bold`, `Family-BoldItalic`,
with extension `.ttf` or `.otf`.

Only fonts that may be redistributed are kept here, unmodified, each
with its licence.  `scripts/fonts/update.py` fetches them from their
upstream source and checks their SHA-256; `--check` only verifies.

| File               | Used by                  | Licence | Source |
|--------------------|--------------------------|---------|--------|
| Carlito-Italic.ttf | hplj4.lay (LaserJet 4/4 Plus panel) | SIL OFL 1.1 (`Carlito-OFL.txt`) | https://github.com/google/fonts/tree/main/ofl/carlito |
| DejaVuSans-Regular.ttf | ibm5110.lay (APL and arrow symbols on the keys) | Bitstream Vera / Arev licence, DejaVu changes public domain (`DejaVuSans-LICENSE.txt`) | https://github.com/dejavu-fonts/dejavu-fonts/releases/tag/version_2_37 (`DejaVuSans.ttf`) |
