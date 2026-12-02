# CMake refactor

We have renamed many cmake options to make the naming more consistent and the options easier to find. But you might need to review your cmake settings when updating to make sure you have the correct settings.
We now group the cmake settings like this:

 - `IVW_APP_*` Enable disable building various apps
 - `IVV_CFG_*` All configuration options, like  PRECOMPILED_HEADERS and PROFILING
 - `IVW_DOXYGEN_*` Doxygen options
 - `IVW_EXTERNAL_*` Add external modules / projects
 - `IVW_MODULE_*` enable/disable modules
 - `IVW_PACKAGE_*` options for installing/creating installers
 - `IVW_TEST_*` option for unit test, integration test, regressions test.
 - `IVW_USE_*` options for enabling/disabling some libraries / tools (sigar, openmp, openexr)
 - `IVW_USE_EXTERNAL_*` enable/disable building various dependences. if off then dependences must be provided externally

Notable changes include:

 - `PRECOMPILED_HEADERS -> IVW_CFG_PRECOMPILED_HEADERS`
 - `IVW_PROFILING -> IVW_CFG_PROFILING`
 - `IVW_OPENMP_ON -> IVW_USE_OPENMP`
