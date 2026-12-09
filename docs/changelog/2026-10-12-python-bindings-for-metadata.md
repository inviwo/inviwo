# Python bindings for MetaData

`MetaData`, `MetaDataMap`, and `MetaDataOwner` are now exposed in `inviwopy`, together with all the `MetaDataType<T>` types registered by the core, i.e. `IntMetaData`, `FloatVec3MetaData`, `StringMetaData`, `StringVectorMetaData`, etc. `MetaDataOwner` is a base class of the python `Volume`, `Layer`, `Image`, `Mesh`, `Property`, `Processor`, `DataFrame`, and `Column` types.
```python
volume.setMetaData("name", "my volume")       # creates a StringMetaData
volume.setMetaData("scale", FloatMetaData(2)) # explicit type
volume.getMetaData("name")                    # "my volume"
volume.getMetaData("missing", 0)              # 0
volume.hasMetaData("scale", FloatMetaData)    # True
volume.metaData["scale"].value = 3.0          # access to the underlying MetaData objects
volume.unsetMetaData("name")
```
`setMetaData` keeps the type of an existing entry if the value can be converted to it, otherwise the type is deduced from the value: `bool` -> `BoolMetaData`, `int` -> `IntMetaData`, `float` -> `DoubleMetaData`, `str` -> `StringMetaData`, `list[str]` -> `StringVectorMetaData`, `dict[str, str]` -> `StringMapMetaData`, and glm types to the corresponding type, e.g. `vec3` -> `FloatVec3MetaData`.
