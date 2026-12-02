# Ports use std::shared_ptr<const T>

* __Ports__ now uses `std::shared_ptr<const T>` for everything. I.e. `DataInport::getData()` now returns a `std::shared_ptr<const T>` and `DataOutport::setData(std::shared_ptr<const T> data)` also takes a shared ptr. Notably the argument to the `DataOutport::setData` is now a `std::shared_ptr<__const__ T>` this means that you can now do `outport.setData(inport.getData());` But on the other hand will you not be able to do:
`outport.getData()->getEditableRepresentation<T>()` since the data is now const. To solve this it is recommended to keep a copy of the `std::shared_ptr<T>` around in the processor instead.
One should take special care when changing data that has already been added to a outport since a different processor might be using that data in a background thread. One might for example use `std::shared_ptr<T>::unique()` to check whether there is someone else holding the data.

* __Image port__ has special overloads for non-const data since they might need to resize the data during resize events. Hence `ImageOutport::setData(std::shared_ptr<T> data)` and `std::shared_ptr<T> ImageOutport::getEditableData()` exists.

* __utilgl__ All the opengl utility functions in shaderutils, textureutils, etc, now uses reference arguments instead of points.
Notably the: ` void setShaderUniforms(Shader& shader, ...) `
functions now take the shader by reference not pointer.
