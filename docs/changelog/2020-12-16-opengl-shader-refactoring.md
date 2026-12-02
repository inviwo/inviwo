# OpenGL Shader refactoring

The constructor of a Shader now takes a specific type `Shader::Build` as argument for indicating whether the shader should be compiled and linked immediately.
When using a bool argument, you will see a deprecation warning and should consider using `Shader::Build::Yes` or `No` instead.
