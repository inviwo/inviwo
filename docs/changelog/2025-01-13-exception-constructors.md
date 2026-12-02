# Exception constructors

With the new `SourceContext` we no longer need to use macros to construct the context when throwing exceptions. The following signatures are now used:
 * For static messages
   ```cpp
   Exception(std::string_view)
   ```
   Example:
   ```cpp
   throw Exception("The operation failed");
   ```
   The Exception constructor will capture the SourceContext from the call site automatically .

 * For dynamic messages
   ```cpp
   Exception(SourceContext context, std::string_view format, Args&&... args)
   ```
   Example:
   ```cpp
   throw Exception(SourceContext{}, "The operation failed because of {}", error);
   ```
   The SourceContext argument will capture the context from the call site.
