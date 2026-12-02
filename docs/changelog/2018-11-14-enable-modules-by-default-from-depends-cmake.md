# Enable modules by default from depends.cmake

Added an option to control if a module should be on by default, and remove the old global setting.
To enable the module by default add the following to the module `depends.cmake` file:
```c++
set(EnableByDefault ON)
```
