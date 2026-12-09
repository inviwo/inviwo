# Refactored Transfer Function

- Renamed `TransferFunctionDataPoint `to `TFPrimitive`
- Renamed `TransferFunctionDataPoint::getRGBA`. Instead use `TFPrimitive::getColor`
- Renamed `TransferFunctionDataPoint::getPos`. Instead use `TFPrimitive::getPosition`
- Renamed `TransferFunctionObserver`. Instead use `TFPrimitiveSetObserver`
- Renamed `TransferFunctionPointObserver`. Instead use `TFPrimitiveObserver`
- TF primitive position type changed from float to double
- Deprecated many Transfer function methods, see deprecation messages.
