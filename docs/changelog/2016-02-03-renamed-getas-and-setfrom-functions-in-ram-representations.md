# Renamed getAs and setFrom functions in RAM representations

The `setValueFrom*` and `getValueAs*` in buffer-, layer- and volumeRAM has been renamed to `getAs*` and `setFrom*` Previously only get function would use normalization. Now there are instead an other set of functions `getAsNormalized*` and `setFromNormalized*` that will apply normalization. Where as neither `setFrom*` or `getAs*` will use any normalization, just plain casting.
