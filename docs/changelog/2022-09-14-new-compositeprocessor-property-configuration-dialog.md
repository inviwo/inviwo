# New CompositeProcessor property configuration dialog

The long deprecated UsageMode has now been removed and with that the only way to select which properties was shown in a `CompositeProcessor`.
To fix that, the `CompositeProcessor` got a new dialog `Configure Properties`, accessible from the context menu in the network editor.
![Configure Properties](images/configure-properties.jpg)
In the dialog one can select which of the properties in the sub network that should be exposed in the `CompositeProcessor`,It is also possible to mark sub properties as read only or invisible to potentially reduce complexity.
