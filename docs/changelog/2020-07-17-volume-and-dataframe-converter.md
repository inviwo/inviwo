# Volume and DataFrame converter

The `VolumeConverter` processor provides functionality for converting a `Volume` to a different data format with optional mapping of data values and custom ranges. The base module now also features a `DataRangeProperty` holding data &value ranges of a volume plus optional overrides.

The CSV reader now distinguishes between integral, floating point, and string/categorical values. Floating point values are stored either in float32 (default) or float64/double columns depending on the `doubleprec` argument in the CSVReader constructor. Since some of the plotting processors are relying on float32 columns, a `DataFrame Float32 Converter` processor was added which converts float64 columns to float32.
