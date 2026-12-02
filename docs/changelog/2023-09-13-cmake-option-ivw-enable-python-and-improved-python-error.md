# CMake option `IVW_ENABLE_PYTHON` and improved Python error handling

A CMake option `IVW_ENABLE_PYTHON` was added to allow for enabling/disabling Inviwo's Python support globally. Python support is enabled by default. If Python support is disabled all modules that depends on python will automatically be disabled.

Error handling when initializing Python modules has been improved in case the Python executable or Python modules cannot be found.

*Note:* Inviwo will not access user site-package folders. Make sure to install the packages site-wide or add your user site-package folder to the environment variable `PYTHONPATH`, for example `PYTHONPATH="%appdata%\Python\Python311\site-packages"` on Windows.
