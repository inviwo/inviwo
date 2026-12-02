# Updated `PositionProperty`

The `PositionProperty`, formerly a `FloatVec3Property`, is now a self-contained composite property that supports a position in world, view, and clip coordinates. Multiple read-only properties provide the transformed position in various coordinate systems. Optionally, the position can be offset to the look-to point of the camera or a custom position. This enables the use of spherical coordinates in a "local" coordinate system, for example a light source circling around a volume that is not centered at (0,0,0).
