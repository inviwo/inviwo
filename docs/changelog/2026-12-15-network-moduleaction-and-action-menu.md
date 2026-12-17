# Network ModuleAction and Action menu in the Inviwo editor

`ModuleAction` now supports a `Network` type with a `std::function<void(ProcessorNetwork&)>`
callback, in addition to the existing `Property`, `Port`, `Processor`, and `ProcessorWidget`
types. Modules can use `InviwoApplication::addModuleAction` to register actions that operate on
the whole `ProcessorNetwork` rather than a specific property, port, processor, or processor
widget.

The Inviwo editor now shows an `&Action` menu in the menu bar, populated with all registered
`Network` type `ModuleAction`s, grouped by their `group` name, similar to how `Property` type
actions are already shown in the context menu of property widgets.
