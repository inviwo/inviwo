# Line renderer: per-vertex line width via `RadiiAttrib` buffer

The line renderer in the BaseGL module now supports per-vertex line widths, enabling tapered or varying-width lines. This feature is enabled if the mesh has a `RadiiAttrib` buffer and can be suppressed via the `overrideLineWidth` flag in `LineData` and `LineSettingsProperty`.
