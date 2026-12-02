# Updated Inviwo Python bindings

The explicit `Vector` types for both scalar and glm vectors were moved from `inviwopy` to the `inviwopy.glm` module.

### Migration guide for Python processors and scripts
- `inviwopy.<type>Vector` needs to be replaced with `inviwopy.glm.<type>Vector`, for example `inviwopy.glm.dvec3Vector`
