# Removed ProgressBar and ActivityIndicator

The Processor `ProgressBar` and `ActivityIndicator` and related `Owner` and `Observer` classes have been removed. The new `Processor::notifyObserversProgressChanged` and `ProcessorObserver::onProcessorProgressChanged` functions replaces them. Most processor using background work, should use the `PoolProcessor`, and are not affected by this change.
