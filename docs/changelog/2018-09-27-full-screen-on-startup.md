# Full screen on startup

Core: Renamed key mapping to fullscreenEvent and instead use fullscreen for a bool property.
You will need to change the key mapping again if you have changed it from shift + f.

Python: Full screen is now exposed as a property in the canvas instead of a function.
