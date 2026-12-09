# SpatialEntity and CoordinateTransformer changes

The `SpatialEntity` class is now limited to 3D coordinates and 4x4 transformation matrics. It no longer has a template parameter for its dimensionality, formerly `SpatialEntity<N>`. Thus, all spatial objects in Inviwo are using 3D coordinates like `Mesh`, `Volume`, and now also image `Layers`. This affects the coordinate transformers, structured grid entities, and spatial samplers. The SpatialSampler supports sampling with both 3D and 2D sampling positions where the third component is either discarded or set to 0, respectively.

### Migration guide
- `SpatialEntity<2>` and `SpatialEntity<3>` need to be replaced with `SpatialEntity`
- The template class `SpatialSamper<>` lost its first template parameter and the time-dependent flag is now explicit. For example, `IntegralLineTracer<SpatialSampler<2, 2, double>>` becomes now `IntegralLineTracer<SpatialSampler<2, double>, false>`.
