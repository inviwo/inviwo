# `SpatialEntity` and `Camera` promoted to double precision

All spatial state in `SpatialEntity` and `Camera` (and their subclasses) has been promoted from `float`/`mat4`/`vec3` to `double`/`dmat4`/`dvec3`. This is a **breaking API change** — downstream code that passes or receives spatial matrices, camera parameters, or bounding boxes must be updated.

### Key changes
- **`SpatialEntity`**: `modelMatrix_`/`worldMatrix_` → `dmat4`; `getOffset`/`getBasis` → `dvec3`/`dmat3`
- **`StructuredGridEntity`**: `getIndexMatrix()` → `dmat4`
- **`Camera`** and all subclasses (`PerspectiveCamera`, `OrthographicCamera`, `SkewedPerspectiveCamera`, `PlotCamera`, `SGCTCamera`): `lookFrom_`/`lookTo_`/`lookUp_` → `dvec3`; view/projection matrices → `dmat4`; `nearPlaneDist_`/`farPlaneDist_`/`aspectRatio_` → `double`
- **`cameradefaults`**: all constants promoted to `dvec3`/`double`
- **`CameraProperty`**: `FloatVec3RefProperty` → `DoubleVec3RefProperty`; `FloatRefProperty` → `DoubleRefProperty`; bounding-box functor `std::function<mat4()>` → `std::function<dmat4()>`
- **Coordinate transformers**: `getMatrix`, `getDataToWorldMatrix`, `getModelToWorldMatrix`, etc. → `dmat4`
- **`TrackballObject`** interface: all `vec3` → `dvec3`
- **Algorithms**: `camerautil::setCameraView`, `util::boundingBox`, `util::minExtentBoundingBox`, etc. now return/accept `dmat4`

```cpp
// Before
Camera(vec3 lookFrom, vec3 lookTo, vec3 lookUp,
       float nearPlane, float farPlane, float aspectRatio);
const mat4& getViewMatrix() const;
mat4 boundingBox(const Volume& volume);

// After
Camera(dvec3 lookFrom, dvec3 lookTo, dvec3 lookUp,
       double nearPlane, double farPlane, double aspectRatio);
const dmat4& getViewMatrix() const;
dmat4 boundingBox(const Volume& volume);
```
