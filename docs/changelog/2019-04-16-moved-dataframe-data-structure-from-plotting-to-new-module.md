# Moved DataFrame data structure from Plotting to new module (DataFrame)

Types of breaking changes:
```c++
#include <modules/plotting/datastructures/dataframe.h>
#include <modules/plotting/datastructures/dataframeutil.h>
#include <modules/plotting/datastructures/column.h>

plot::DataFrame
plot::Column
```

which need to be changed to
```c++
#include <inviwo/dataframe/datastructures/dataframe.h>
#include <inviwo/dataframe/datastructures/dataframeutil.h>
#include <inviwo/dataframe/datastructures/column.h>
// Namespace plot removed
DataFrame
Column
```

Also added a reader for JSON-files which outputs a DataFrame.
