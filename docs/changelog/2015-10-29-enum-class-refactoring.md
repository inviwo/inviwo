# Enum class refactoring

__Enum refactoring:__
* `enum DataFromatEnums::Id` -> `enum class DataFormatId`, camelcased
* `enum DataFromatEnums::NumericType` -> `enum class NumericType`, camelcased
* `enum ShadingFunctionEnum` -> `enum class ShadingFunctionKind`, camelcased
* `enum UsageMode` -> `enum class UsageMode`, camelcased
* `DrawMode` camelcased
* `enum InteractionEventType` -> `enum class InteractionEventType`, camelcased
* `enum GlVendor` -> `enum class GlVendor`, camelcased
* `enum GLFormats::Normalization` -> `enum class GLFormats::Normalization`, camelcased
* `enum CLFormats::Normalization` -> `enum class CLFormats::Normalization`, camelcased
* `enum InvalidationLevel` -> `enum class InvalidationLevel`, camelcased

The enums has also been made into a consistent camel case.
To simplify refactoring there is a script in `tools/refactoring/enumfixes.py` that one can run to update code. You only have to specify the relevant paths in the script first.
