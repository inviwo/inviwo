# Pascal case enums and ProcessorInfo class

* __Generic Types__ `BufferType`, `BufferUsage`, `DrawType`, and `ConnectivityType` have had their members renamed to pascal case. Use `tools/refactoring/enumfixes.py` to update your code.
* __Processor__ InviwoProcessorInfo macros has been removed. Use ProcessorInfo class.
* __Processor__ Virtual initialize and deinitialize function has be removed. Use constructor.
* __Processor__ enable/disable evaluation function has been removed. It was rarely used and the new NetworkLock is easier to use.
