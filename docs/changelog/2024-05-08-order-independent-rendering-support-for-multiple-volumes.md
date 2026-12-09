# Order-independent rendering support for multiple volumes and meshes

The OIT module now contains functionality for volume rendering in combination with transparent meshes. Two processors, `Volume Rasterizer` and `Mesh Volume Renderer`, have been added. The former creating a rasterization object for a volume and transfer function and the latter being able to render multiple volumes and meshes at the same time.
