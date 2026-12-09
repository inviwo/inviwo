# InviwoApplicationQt removed

The `InviwoApplicationQt` class has been removed in favor of using a standalone `InviwoApplication` and a `QApplication` to reduce the coupling and increase flexibility.
The functionality earlier found in `InviwoApplcationQt` can now be accessed as a set of utility functions in `qt/applicationbase/qtapptools.h`
