# Transfer Function Editing

Added some utility functions for editing transfer functions:

 * **flip positions** - swap the positions of all TF primitives with respect to their range
 * **interpolate alpha** - interpolates the alpha values of all TF primitives in between the left-most and right-most TF primitive
 * **equalize alpha** - averages the alpha value of all selected TF primitives

These functions are accessible under `Transform` in the context menus of both TF editor and respective TF properties. All functions are applied to the current selection or the entire TF, if nothing is selected.
