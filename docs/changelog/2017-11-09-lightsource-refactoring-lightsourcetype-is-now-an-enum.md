# Lightsource refactoring, LightSourceType is now an enum class and uses lower case.

- Replace `LightSourceType::Enum` with `LightSourceType`
- Replace `LIGHT_AREA`, `LIGHT_CONE`, `LIGHT_POINT`, `LIGHT_DIRECTIONAL` with `area`, `cone`, `point`, `directional`
