# Volume Units

Volumes now have units and names for both axes and data. The data unit and name are stored in `volume.dataMapper_.valueAxis.name` and  `volume.dataMapper_.valueAxis.unit` and the axes unit and names are in `volume.axis[i].name` and `volume.axis[i].unit`.
Inviwo now uses the Units library from LLNL (https://github.com/LLNL/units). The library handles parsing units from string `v = units::unit_from_string("m/s")` it can also handle unit calculations, i.e. `v * v`.
For printing units we have added fmt support. See `inviwo/include/inviwo/core/datastructures/unitsystem.h` for details about the formatting.
Some of the processor now also handle showing units, like the `VolumeAxis`, and `ColorScaleLegend`. The transfer function editor will also show units if available.
The `dat` and `ivf` volume file readers also got support for setting axis/data names and units.
