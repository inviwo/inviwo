# Breaking changes for Processor::isReady, Processor::performEvaluationRequest

Before this change, we could not detect when the Processor::isReady status changed. We introduced a StateCoordinator to resolve this issue and improve network evaluation. Only processors that have a sink among its decedents will now be evaluated.

- Processor performEvaluationRequest has been removed, instead call `Processor::invalidate` to trigger a network evaluation.
- If you happen to override ```Processor::isReady()```, that will no longer work. You instead have to set the updater for the ```isReady_``` StateCoordinator. Most likely, you will just need to move your isReady code to a functor and set it in the constructor of your processor:
```c++
// (default isReady() behavior)
isReady_.setUpdate([this]() { return allInportsAreReady(); });
```
- This also applies to `isSink_` and `isSource_` in a similar manner. To mark a processor as sink, use `isSink_.setUpdate([]() { return true; });`

Note that you can use `Inport::setOptional(true)` if you want your processor to process even though the port is not connected instead of changing isReady.

Ready status is now pushed from outport to inport to processor, making it an observable in ProcessorObserver.
As this is now a state that is pushed instead of pulled you should also call ```isReady_.update()``` when ever the outcome of the functor above might change. This does not apply to ports, e.g. `onConnect` and `onDisconnect`, since ports already call  `isReady_.update()` on connect and disconnect.
