# - Moved the QtWidgets project into the modules folder.

Moved `InviwoApplicationQt` from `QtWidgets` into a new project InviwoQtApplicationBase.
If a module was using `InviwoApplicationQt` to get the main window, for example:
```cpp
#include <inviwo/qt/qtwidgets/inviwoapplicationqt.h>
auto app = dynamic_cast<InviwoApplicationQt*>(InviwoApplication::getPtr());
auto mainWindow = app->getMainWindow();
```
This can be exchanged with:
```cpp
#include <modules/qtwidgets/inviwoqtutils.h>
auto mainWindow = utilqt::getApplicationMainWindow();
```

Perform search and replace to accommodate changes:
Search:  `#include <inviwo/qt/widgets/inviwoapplicationqt.h>``
Replace: `#include <inviwo/qt/applicationbase/inviwoapplicationqt.h>`
Furthermore, make your project depend on `InviwoQtApplicationBase` instead of `InviwoQtWidgets`

Search: `inviwo/qt/widgets/`
Replace: `modules/qtwidgets/`
