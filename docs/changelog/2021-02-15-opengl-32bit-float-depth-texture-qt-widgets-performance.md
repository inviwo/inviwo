# OpenGL 32bit float depth texture, Qt Widgets performance

Depth layers of `ImageGL` now use 32bit float depth textures by default instead of 24bit int.
Improved performance in the Qt property lists by disabling and enabling layouting when doing lots of changes. `PropertyOwner` got `clear()` and `empty()` methods.
