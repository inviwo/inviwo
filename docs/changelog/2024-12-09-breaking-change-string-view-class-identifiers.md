# __Breaking__ change: string_view class identifiers

All base classes that have a `virtual std::string getClassIdentifier() const` were refactored into `virtual std::string_view getClassIdentifier() const`. This is done to avoid string allocations.
If you have a class that derives from `Inport`, `Outport`, `Property`, `Metadata`, `Camera`, `animation::Track` or `animation::Interpolation` and with a override of
```cpp
virtual const std::string getClassIdentifier() const override;
```
you need to change that to
```cpp
virtual const std::string_view getClassIdentifier() const override;
```
In most cases the corresponding implementation can just return a string literal:
```cpp
const std::string_view MyClass::getClassIdentifier() const {
   return "org.something.myclass"
};
```
If the the return value depends on a template parameter, consider doing something similar to `include/inviwo/core/properties/ordinalproperty.h`

The trait classes `DataTraits` and `PortTraits` now use `static constexpr std::string_view classIdentifier()` by default.
Look at `inviwo/core/datastructures/data/datatraits.h` for more information.

If you have custom "Data" type that you use with `DataInport` or `DataOutport` you will need to make sure that your class have a `static constexpr std::string_view classIdentifier`, `static constexpr std::string_view dataName`, and `static constexpr constexpr uvec3 colorCode`. For example see `include/inviwo/core/datastructures/geometry/plane.h`
```cpp
    static constexpr std::string_view classIdentifier{"org.inviwo.Plane"};
    static constexpr std::string_view dataName{"Plane"};
    static constexpr uvec3 colorCode{225, 174, 225};
```
If you don't want to or can not add any member to the class you can specialize `DataTraits`. See `include/inviwo/core/datastructures/datatraits.h` for details.
