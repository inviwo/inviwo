# Portable `util::concat` range adaptor (`std::views::concat` backport)

A new header `include/inviwo/core/util/concat.h` provides a portable implementation of `std::views::concat` (C++26), which is not yet available in Clang/libc++. It only implements forward_iterators.

- **`concat_view`** — variant-based iterator that lazily concatenates multiple ranges of a common reference type; supports input/forward/bidirectional iteration and `std::ranges::view_interface` helpers
- **`util::concat`** — factory function wrapping each range via `std::views::all` so temporaries are handled safely; works with pipe composition

```cpp
std::vector<int> a{1, 2, 3};
std::array<int, 2> b{4, 5};

for (int x : util::concat(a, b)) { ... }  // 1 2 3 4 5

auto evens = util::concat(a, b)
           | std::views::filter([](int x){ return x % 2 == 0; });
```
