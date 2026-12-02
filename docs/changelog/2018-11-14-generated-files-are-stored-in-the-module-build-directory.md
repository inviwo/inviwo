# Generated files are stored in the module build directory

Generated files are now stored in the corresponding `CMAKE_CURRENT_BINAY_DIR` for the subdirectory in question.
For a module this means `{build folder}/modules/{module name}`. `CMAKE_CURRENT_BINAY_DIR/include` path is added as an include path for each module. Hence, the generated headers are put in
```
{build folder}/modules/{module name}/include/{organization}/{module name}/
```
Same is true for the generated headers of inviwo core, like `moduleregistration.h`. They are now placed in:
```
{build folder}/modules/core/include/inviwo/core/
```
Which means that for the module loading in apps
```c++
#include <moduleregistration.h>
```

needs to be changed to
```c++
#include <inviwo/core/moduleregistration.h>
```
