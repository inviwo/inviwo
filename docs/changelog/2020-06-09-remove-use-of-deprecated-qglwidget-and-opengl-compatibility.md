# Remove use of deprecated QGLWidget and OpenGL compatibility mode

In case you have built a custom Qt application your main file need be updated to enable shared OpenGL context, see apps/inviwo/inviwo.cpp.
We now also use QOffScreenSurface for default OpenGL context and threaded rendering instead of a custom hidden window.
