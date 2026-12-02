# Lossy representations and GL storage formats

Data representations can now be marked as lossy, see `DataRepresentation::isLossy()`. A lossy representation holds a reduced version of the data, for example a float16 texture created from a float32 `VolumeRAM`. It can be valid and is returned by `getRepresentation`, but `Data` never uses it as the source when updating or creating other representations, nor for queries like `Volume::getDataFormat()`. Anything converted from a lossy representation is lossy as well. `getEditableRepresentation`, `invalidateAllOther`, and `addRepresentation` clear the flag and make the representation the source of truth.

The OpenGL module uses this to let the GL representations of a `Volume` or `Layer` use a lower precision storage format. Request one with `utilgl::setStorageFormat` (`modules/opengl/storageformat.h`). It is stored as a `StringMetaData` under the key `utilgl::storageFormatMetaDataKey`.
```cpp
utilgl::setStorageFormat(volume, utilgl::StorageFormat::Float16); // float32 -> GL_R16F texture
utilgl::setStorageFormat(layer, utilgl::StorageFormat::Float32);  // float64 -> float32 texture
```
Supported mappings are Float64 -> Float32/Float16, Float32 -> Float16, UInt16 -> UNorm8, and Int16 -> SNorm8. The GL representation still reports the data format of the source data, i.e. `VolumeGL::getDataFormat()` can differ from `VolumeGL::getTexture()->getDataFormat()`. Use the texture format when interpreting GPU data directly, see also `utilgl::getGLFormat(const Texture&)`.
