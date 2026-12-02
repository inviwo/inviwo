# Python bindings for the ResourceManager

The resource tracking classes are now exposed in `inviwopy`: `Resource`, `ResourceMeta`, `ResourceManager`, and `ResourceManagerObserver`, as well as the resource keys `RAM`, `GL`, and `PY` and the `add`/`move`/`remove`/`meta`/`toPY` functions of the C++ `inviwo::resource` namespace in the `inviwopy.resource` submodule. The application instance is available as `inviwopy.app.resourceManager`, and `inviwopy.app.systemSettings` gives access to the `SystemSettings` (resource tracking is off by default, see `enableResourceTracking`). `ResourceManagerObserver` can be subclassed in Python to get notified about added, updated, and removed resources. The identifier of the `SystemSettings` property was fixed from `enableResurceTracking` to `enableResourceTracking`, a previously saved value of that setting is not restored.
```python
import inviwopy
from inviwopy import resource

rm = inviwopy.app.resourceManager
for group, name in enumerate(rm.names):
    print(f"{name}: {rm.size(group)} resources, {rm.totalByteSize(group)} bytes")
    for res in rm.resources(group):
        print("  ", res)

class Observer(inviwopy.ResourceManagerObserver):
    def onDidAddResource(self, group, index, res):
        print(f"added {res.desc} to {rm.names[group]}")

observer = Observer()  # keep a reference, the manager does not own the observer
rm.addObserver(observer)
```
