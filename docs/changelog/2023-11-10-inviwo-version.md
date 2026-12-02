# inviwo::Version

The Inviwo `Version` class can now handle full [Semantic Versioning](https://semver.org/) including pre-release annotations and build tags.
A new CMake flag `IVW_CFG_BUILD_VERSION` was added to control the build tags of the current Inviwo version.
The tags will be added to the installer filename etc., and can be used to differentiate between different builds of the same version.
