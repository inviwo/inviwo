# UTF-8 support

Internally, Inviwo relies on UTF-8 encoded strings, i.e. strings with multibyte encoding stored in a std::string. In order to access files which contain unicode characters in the file name, one should use `filesystem::fstream()`, `filesystem::ifstream()`, and `filesystem::ofstream()`. These functions create and return a `std::*stream` object for the given file name.

The call `auto f = filesystem::fstream(filename, mode);` is functionally equivalent to the statement `std::fstream f(filename, mode);`. No checks whether the file exists or was successfully opened are performed. That is, the caller has to check it. For more details check the documentation of `std::fstream`.

This is necessary since the Visual Studio compiler does not have support for handling UTF-8 encoded strings in `std::*stream(filename)`. See also comments on `filesystem::*stream()` in `core/util/filesystem.h`.
