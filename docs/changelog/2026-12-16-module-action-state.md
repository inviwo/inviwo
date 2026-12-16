# Module action state callbacks

Module actions can provide a `stateCallback` for their target type to dynamically return
`Enabled`, `Disabled`, or `Unavailable` when a menu is built. Unavailable actions are hidden;
without a callback, actions are enabled. This replaces the fixed `state` member and the
processor-only `processorFilter`.
