# Deprecating Callback Registration of Member Functions

The interface of ports and properties offers callback registration using lambda expressions as well as member functions. It was decided to deprecate the usage of member functions in this context. Consider registering lambda expression instead.
The functions in question have been marked as deprecated (`[[deprecated]]`) and warnings should appear during compilation. Using pre-compiled headers on MSVC is known to suppress those, though.

This immediately affects `Inport`, `Outport`, and `Property` (in particular `onChange(T* object, void (T::*method)())`, `onInvalid()`, `removeOnChange()`, `removeOnInvalid()`.

We will remove the respective deprecated functions at some point in the future.
