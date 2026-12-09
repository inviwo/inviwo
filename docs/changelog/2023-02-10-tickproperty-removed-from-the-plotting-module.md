# TickProperty removed from the plotting module

The `TickProperty` provided by the `plotting` module was removed as it only added one more level of nested properties. Both `MajorTickProperty` and `MinorTickProperty` should be used directly instead.
