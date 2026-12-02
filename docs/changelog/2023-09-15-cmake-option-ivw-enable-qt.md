# CMake option `IVW_ENABLE_QT`

A CMake option `IVW_ENABLE_QT` was added to allow for enabling/disabling Inviwo's Qt support globally. Qt support is enabled by default. If Qt support is disabled all modules that depend on Qt will automatically be disabled.

At the same time the `IVW_USE_*` (`IVW_USE_OPENMP`, `IVW_USE_OPENEXR`, `IVW_USE_TRACY`) variables were renamed to `IVW_ENABLE_*` for consistency.
