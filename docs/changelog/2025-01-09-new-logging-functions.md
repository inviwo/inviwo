# New Logging functions

The existing macro based logging functions `LogInfo`, `LogWarn`, `LogError` and there `_Custom` versions are superseded by a new API that takes advantage of `std::source_location`, meaning, we no longer need any macros.

The new log functions all live in the `inviwo::log` namespace. They either take an explicit `SourceContext` argument, or automatically extract one from the call site. All functions that take a `fmt::format_string` do compile time format checks.

#### Basic logging
```cpp
log::info(fmt::format_string<Args...>, Args&&...)
log::warn(fmt::format_string<Args...>, Args&&...)
log::error(fmt::format_string<Args...>, Args&&...)
```
#### Runtime Log Level
```cpp
log::report(LogLevel, SourceContext, fmt::format_string, Args&&...)
log::report(LogLevel, SourceContext, std::string_view)
log::report(LogLevel, std::string_view)
log::message(LogLevel level, fmt::format_string<Args...>, Args&&...)
```
#### Log Exceptions
 ```cpp
log::exception(const Exception&)
log::exception(const std::exception&)
log::exception(std::string_view)
log::exception()
```
#### Log to a custom logger
```cpp
log::report(Logger&, LogLevel, SourceContext, fmt::format_string, Args&&...)
log::report(Logger&, LogLevel, SourceContext, std::string_view)
log::report(Logger&, LogLevel, std::string_view)
log::message(Logger&, LogLevel level, fmt::format_string<Args...>, Args&&...)
```
