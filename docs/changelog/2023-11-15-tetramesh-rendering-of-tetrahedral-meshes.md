# TetraMesh - Rendering of tetrahedral meshes

The new module `TetraMesh` adds basic support for rendering unstructured, tetrahedral meshes like the `TetraMeshVolumeRaycaster` processor. The current implementation relies on [Shader Storage Buffers Objects](https://www.khronos.org/opengl/wiki/Shader_Storage_Buffer_Object) (OpenGL 4.3).
The class `TetraMesh` provides a common interface for arbitrary tetrahedral grids. The data upload to the GPU with the necessary data required for rendering is managed by `TetraMeshBuffers`. See for example `VolumeTetraMesh` and, alternatively, `VTKTetraMesh` in the topovis/ttk module. Example workspaces are included in both the TetraMesh module ([tetramesh/tetrameshraycasting.inv](file:modules/tetramesh/data/workspaces/tetrameshraycasting.inv)) and the topovis/ttk module ([ttk/vtk-tetrahedral-mesh.inv](file:misc/ttk/data/workspaces/vtk-tetrahedral-mesh.inv)).

Enable the topovis/ttk module from the [Inviwo modules repo](https://github.com/inviwo/modules/) for supporting and rendering VTK unstructured grids.

![TetraMesh volume raycasting of a VTK unstructured grid](images/tetramesh-raycasting.jpg)
