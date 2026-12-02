# DataMapper: symmetric signed fixed-point normalization

The `DataMapper` was extended to use either asymmetric or symmetric ranges to be consistent with the OpenGL  implementation. From version 4.2 and above, OpenGL uses a symmetric range to convert between normalized
fixed-point integers and floating point values. For example, the range [-127, 127] is used
for the normalization of 8bit signed integers instead of [-128, 127].

In order to match the normalization of signed integer formats on the GPU, the symmetric
normalization has to be used in the DataMapper for OpenGL >= 4.2. Use the utility function `OpenGLCapabilities::isSignedIntNormalizationSymmetric()` to determine whether symmetric or asymmetric ranges are used by OpenGL.

See OpenGL 4.6 specification, Section 2.3.5 Fixed-Point Data Conversion.
