# TexCoordAttrib naming fixes

Fixed some naming inconsistencies regarding texture coordinate vertex attributes and buffers. Renamed `BufferType::TexcoordAttrib` to `BufferType::TexCoordAttrib` (`geometrytypes.h`) and `buffertraits::TexcoordBuffer` to `buffertraits::TexCoordBuffer` (`typedmesh.h`). The buffer name of `TexCoordAttrib` now maps to `TexCoord` (previously `Texture`), which is relevant when using the `MeshShaderCache`.

In case you use the `MeshShaderCache` in connection with `TexCoordAttrib` you may need to adjust your shader. If the attribute is available, `HAS_TEXCOORD` is defined and `in_TexCoord` holds the value (previously `HAS_TEXTURE/in_Texture`).
