# The PropertyListWidget defaults to showing one processor

Previously the `PropertyListWidget` has shown the properties of all selected processors in the network.
This can sometimes be very slow to render for large selections, and in most cases one does not care about the properties when selecting many processors.
But one will usually do some operation on the processor network (move/copy/delete/etc.).
So to make the behavior better, we now only show the properties of the first selected processor if multiple processors are selected.
By holding down <kbd>shift</kbd> during the selection all properties will be shown.
