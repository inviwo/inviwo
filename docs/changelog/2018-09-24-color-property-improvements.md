# Color property improvements

Updated the color property widget which allows to edit colors directly. Supports floating point range `[0,1]`, int range `[0,255]`, and hex color codes (`#RGB`, `#RGBA`, `#RRGGBB`, `#RRGGBBAA`).
Invalid input is indicated by red border and changes discarded if either `<Esc>` is pressed or the widget looses focus.
