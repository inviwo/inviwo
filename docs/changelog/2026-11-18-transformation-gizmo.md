# Transformation Gizmo

Added a transformation gizmo similar to the ones used in popular 3D modeling software.
The gizmo is used to interactively modify the transformations of a Layer, Mesh, of Volume with the corresponding `Transform <Layer/Mesh/Volume> Gizmo` processor. Translation and rotations can be applied in global or local reference frames, that is in World, Model, and Data coordinates, respectively. The `Gizmo Renderer` is responsible for rendering the gizmo on top of the geometry and provides various customization options.

Check out the `transformgizmo.inv` example workspace in the BaseGL module on how to use the gizmo.
