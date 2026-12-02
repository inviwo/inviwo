# Unicode-aware string comparison and `CodePointsAdaptor` range adaptor

A new header `include/inviwo/core/util/utfutils.h` has been added, replacing the ASCII-only `CaseInsensitiveEqual`/`CaseInsensitiveLess` in `stringconversion.h` with Unicode-correct implementations backed by utf8cpp. Two new case-sensitive counterparts are also added.

- **`detail::CodePointsAdaptor`** — C++23 `range_adaptor_closure` that decodes `char` (UTF-8) or `wchar_t` ranges into `int32_t` code points; supports both call and pipe syntax
- **`CaseInsensitiveEqual` / `CaseInsensitiveLess`** — Unicode-aware, replacing the old `std::tolower` byte-level comparisons; handle all four `string_view`/`wstring_view` cross-type overloads
- **`CaseSensitiveEqual` / `CaseSensitiveLess`** — new, same cross-type overload structure
- All four functors carry `using is_transparent = int` for heterogeneous container lookup

```cpp
// Pipe syntax over UTF-8
for (int32_t cp : "café"sv | views::codePoints) { ... }
```
