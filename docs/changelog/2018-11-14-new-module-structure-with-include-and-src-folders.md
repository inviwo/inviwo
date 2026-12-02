# New module structure with include and src folders

New Module structure. We have introduced a new module structure where we separate headers and source files in the same way as it was already done for the core part of inviwo. Hence, module headers should now be placed under the include folder like:
```
.../{module name}/include/{organization}/{module name}/
```
and sources goes in the source folder:
```
.../{module name}/src/
```
`{module name}` it the lower case name of the module, `{organization}` default to inviwo but can be user-specified.
The headers can then be included using
```c++
#include <{organization}/{module name}/header.h>
```
The implementation is backwards compatible so old modules can continue to exist, but the structure is considered deprecated.
The main reasons for the change are to make packaging of headers easier and to prevent accidentally including headers from modules without depending on them.
