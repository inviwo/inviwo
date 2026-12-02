# Box selection in Parallel Coordinates Plot and OrthographicAxis2D

Box selection was added to the Parallel Coordinates Plot (PCP). It supports selecting lines anywhere in the PCP or data values located on the columns.
The `Orthographic Axis2D` processor also supports a box selection and propagates these interactions with `AxisRangeEvents`. For an example implementation check out the `DataFrame To Mesh` processor, which uses `AxisRangeEvents` to select and filter a DataFrame.
