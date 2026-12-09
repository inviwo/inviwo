# CompositeProperty collapse & expand

Composite properties can now be collapsed and expanded in different ways using `CompositeProperty::setCollapsed(CollapseAction action, CollapseTarget target)`. Action is either `Collapse` or `Expand` whereas the target defines the affected properties:

+ `CollapseTarget::Current` affects only the property
+ `CollapseTarget::Recursive` affects the property and all nested composite properties
+ `CollapseTarget::Children` affects only direct child composite properties
+ `CollapseTarget::Siblings` affects all siblings of the property which are composite properties

This functionality is also accessible via the context menu of a composite property in the property list.
![CompositeProperty Collapse & Expand](images/compositeproperty-collapse.jpg)
