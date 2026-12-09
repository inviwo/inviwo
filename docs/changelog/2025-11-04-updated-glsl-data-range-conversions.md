# Updated GLSL data range conversions

Utility functions `getValueTexel()` were added to `utils/sampler2d.glsl` and `utils/sampler3d.glsl`. These functions are similar to `getNormalizedTexel()` but instead return the sampled texture value in value space.

Similarly, `mapFromValueToGLOutput()` (`utils/conversion.glsl`) was added to convert values back from value space to the GLSL ouptut range corresponding to the underlying data format of the output texture. Use `utilgl::createOutputConversion()` from `glformatutils.h` to generate the required conversion map, which then can be set in the shader with `utilgl::setShaderUniforms()`.
