# DataFrame & CategoricalColumn clean-up

The DataFrame interface was cleaned up. `getAsDVecn()` and `std::shared_ptr<DataPointBase> get(size_t idx, bool getStringsAsStrings) const` were removed from `Column`.
`CategoricalColumn` no longer derives from `TemplateColumn<std::uint32_t>`. Its const iterators (`CategoricalColumn::begin()`, `CategoricalColumn::end()`) can be used to iterate over the entire column to access the categorical values directly. Alternatively, `CategoricalColumn::values()` provides an iterator range from `begin()` to `end()`.
```c++
CategoricalColumn col("example", {"first", "second"});
for (auto v : col) {
    std::cout << "value: " << v;
}
```
