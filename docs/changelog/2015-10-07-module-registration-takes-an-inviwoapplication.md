# Module registration takes an InviwoApplication

__Modules__ The module registration has change a bit a module now has to take a  `InviwoApplication*` in the constructor, like:
```cpp
class IVW_MODULE_BASEGL_API BaseGLModule : public InviwoModule {
public:
    BaseGLModule(InviwoApplication* app);
};
```
And then pass that on to the base class together with the module name
```cpp
BaseGLModule::BaseGLModule(InviwoApplication* app)
  : InviwoModule(app, "BaseGL") {
```
There is also not any `initialize()` do `deinitialize()` function anymore, just use the constructor and destructor.

The MACROS for registering object in the module are now replaced by proper function. The most common one for processor now look like this:
```cpp
registerProcessor<Background>();
```
For other object refer to InviwoModule.

Is is also generally encouraged to avoid using any singletons, especially during initialization but also in general. In the long run we are working on removing most of the.
