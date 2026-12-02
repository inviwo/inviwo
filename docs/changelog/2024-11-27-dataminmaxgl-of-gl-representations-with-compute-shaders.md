# `DataMinMaxGL` of GL representations with Compute Shaders

The class `DataMinMaxGL`  provides functionality to determine min/max values of Buffers, Layers, and Volumes on the GPU. The implementation utilizes compute shaders directly accessing the corresponding GL representations. Since there is some overhead regarding managing shaders, an instantiation of `utilgl::DataMinMaxGL` should be kept around for subsequent calls of `DataMinMaxGL::minMax()`.

Check with `utilgl::DataMinMaxGL::isSuppportedByGPU()` whether the graphics hardware and driver support compute shaders and necessary OpenGL extensions. If there is no GPU support available, `DataMinMaxGL` will fall back on determining min/max values with `util::*MinMax()` using RAM representations (`<modules/base/algorithm/dataminmax.h>`).
