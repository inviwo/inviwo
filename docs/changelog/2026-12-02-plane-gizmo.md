# Plane Gizmo and multiple gizmos in the Gizmo Renderer

The new `Plane Gizmo` processor (`org.inviwo.PlaneGizmo`) creates a list of planes in world space, each with its own interactive gizmo. Planes are added and removed through a list property and each plane has a point, a normal, and toggles for including the plane in the output and showing its gizmo. The gizmo can either be aligned with the plane, its z axis being the plane normal, or with the world axes. The planes are output directly as a `std::vector<Plane>`, which can be connected to any `FlatMultiDataInport<Plane>`, for example in `Mesh Plane Clipping`.

The `Gizmo Renderer` now accepts multiple connections as well as vectors of `GizmoData`, and renders all incoming gizmos in a single pass, with the gizmo of an ongoing interaction on top. Existing workspaces are not affected.

`Gizmo::setBasis(dmat4 basis, CoordinateSpace space)` was added to set a gizmo basis in world coordinates while having the gizmo axes aligned with the basis instead of the world axes, without the need for a `SpatialEntity`.
