# `getIdentifier` now returns `std::string_view`

The `getIdentifier` method in several core classes has been updated to return `std::string_view` instead of `const std::string&`. This change improves performance by avoiding unnecessary string copies and allocations.

Affected classes include:
- `Property`
- `CompositeProperty`
- `PropertyOwner`
- `Processor`
- `WorkspaceAnnotations`
- `Settings`
- Various classes in the Animation and BaseGL modules

Additionally, methods such as `getDisplayName` and `getPath` in `Property` now also return `std::string_view`. Code relying on these methods may require adjustments.
