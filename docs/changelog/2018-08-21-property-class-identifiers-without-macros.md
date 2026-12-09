# Property class identifiers without macros

The property class identifier system no longer uses the `InviwoPropertyInfo` / `PropertyClassIdentifier` macros but rather implements
```c++
virtual std::string getClassIdentifier() const override
```
The static class identifier
```c++
static const std::string CLASS_IDENTIFIER
```
can still be added manually, but the preferred way is to either use
```c++
static const std::string classIdentifier
```
or specialize the `PropertyTraits` like:
```c++
template <>
struct PropertyTraits<MyProperty> {
    static std::string classIdentifier() {
        return "org.somename.myproperty";
    }
};
```
To access a class identifier of a property type statically, the `PropertyTraits` class should be used
```c++
PropertyTraits<MyProperty>::classIdentifier()
```
instead of accessing the `CLASS_IDENTIFIER` directly.

An enum traits class has been added to help working with enums and serialization, especially in the case of OptionProperties.
For example given an enum:
```c++
enum class MyEnum { a, b };
```
EnumTraits can be specialized to provided a name for `MyEnum`, i.e.
```c++
template <>
struct EnumTraits<MyEnum> {
    static std::string name() {return "MyEnum"; }
};
```
This name will then be used by the TemplateOptionProperty in its class identifier.
```c++
TemplateOptionProperty<MyEnum> prop("test","test");
prop.getClassIdentifier();
```
which will use
```c++
PropertyTraits<TemplateOptionProperty<MyEnum>>::classIdentifier;
```
which then resolves to
```c++
"org.inviwo.OptionPropertyMyEnum";
```
This makes it possible to differentiate `MyEnum` from other enum TemplateOptionPropertys.
