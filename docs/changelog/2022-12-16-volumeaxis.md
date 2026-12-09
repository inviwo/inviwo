# VolumeAxis

The default settings and alignments of the `VolumeAxis` processor, which renders x, y, and z axes next to a volume, have been reworked. It is now possible to define axis, caption, and label offsets as well as tick lengths relative to the extent of the input volume compared to absolute lengths in world coordinates. This links the axes settings more closely with the volume size and therefore no adjustments are needed when switching to a volume with a different extent.
The `Offset Scaling` property currently supports the following modes:
- **None** No scaling, offsets and lengths are given in world coordinates.
- **Min** (default) Relative scaling based on the shortest extent of the volume. Useful when visualizing a growing volume.
- **Max** Relative scaling based on the longest extent of the volume. Useful when visualizing a shrinking volume.
- **Mean** Relative scaling basd on the mean volume extent.
- **Diagonal** Relative scaling based on the diagonal of the volume.
