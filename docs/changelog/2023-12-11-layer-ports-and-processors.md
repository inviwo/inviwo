# `Layer` ports and processors

Added Layer inports and outports to handle 2D data as individual layers without any depth or picking information being attached. Similar to `Mesh`, a `Layer` is a spatial entity with its own basis and offset. Layers can be extracted from an `Image` with the `Image To Layer` processor or converted back with `Layer To Image`. Alternatively, the layer can be rendered directly in 3D with the `Layer Renderer`. Additional utility processors exist as well:
- `Layer Source` for loading an image directly as `Layer`
- `Layer Combiner` combining up to four layer channels inta a single layer
- `Layer Shader` runs a custom fragment shader to process a layer
- `Layer Bounding Box` creates a line mesh representing the boundaries of the layer based on its basis and offset
- `Layer Information` shows basic layer information similar to `Image Information` and `Mesh Information`
- `Transform Layer` applies a 3D transformation to a layer

Data visualizers for Layer ports are available, too.
