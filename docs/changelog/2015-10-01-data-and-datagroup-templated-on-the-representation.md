# Data and DataGroup templated on the representation

* __Data__ `Data` and `DataGroup" is now templated with respect to the `DataRepresentation` that they have.
* __Converters__ The converter are now typed with From and To templates.
* __Geometry Types__ all the enums CoordinatePlane, CartesianCoordinateAxis, BufferUsage, DrawType, ConnectivityType are now enum classes.
* __Buffers__ The buffers have been updated. The old `Buffer` is now a abstract `BufferBase` and the old `BufferPrecision<T>` is now `Buffer<T>` this is the class you should use. The BufferType member/template argument has been removed from both `Buffer` and `BufferRepresentation` and is now handled by the `Mesh`. Because of this most typedef for `Buffer` and `BufferRAM` has now been removed. To create a `BufferRAM` you would now to this: `auto repr = std::make_shared<BufferRAMPrecision<vec3>>()` and then add it to a `Buffer` with `auto buffer = std::make_shared<Buffer<vec3>>(repr);`
* __Multiple context__ there is now basic support for using OpenGL from multiple thread. Call `RenderContext::getPtr()->activateLocalRenderContext();` before using OpenGL.
* __Data Readers__ The Data Reader base class has been clean up. Now there is only one function to implement: `virtual std::shared_ptr<T> readData(const std::string filePath) = 0;`
* __DiskRepresentationLoader__ there is a new class DiskRepresentationLoader to handle the old `DataReader::readData`, and `DataReader::readDataInto` with a cleaner interface without any `void*`. and a `RawVolumeRAMLoader` class that is used in by the "dat", "ivf", "raw" readers.
