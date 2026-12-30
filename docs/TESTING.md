# Testing

All tests use Catch2 v3. Run them locally with:

```bash
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The test files are:

- `tests/small_vector_test.cpp`: inline storage and allocation behavior with a counting allocator, growth beyond `N`, inline and heap move semantics, moved-from state, `push_back` of an element already in the vector during growth, the strong guarantee when `ThrowOnNthCopy` throws during growth, random access iterator checks, standard operations (`insert`, `erase`, `resize`, `clear`), insertion and assignment from an element of the same vector, single-pass input iterators, move-only elements, swapping inline and heap storage, allocator identity with `pinned_allocator`, and `reserve()`/`at()` exceptions.
- `tests/flat_map_test.cpp`: `insert`, `find`, and `erase`; `sorted_unique` validation, including size mismatch and non-increasing keys with the exact `std::invalid_argument` messages; transparent lookup with `std::less<>` and `std::string_view`; `operator[]`, `insert_or_assign`, `try_emplace`, `lower_bound`, and `value_comp()`; random access iterators and read-only keys; comparison counting for linearithmic bulk insertion (`bulk_insert_is_linearithmic`); range insertion preserving existing values for duplicate keys; transparent `erase` and `contains`; allocation counts with a counting allocator; exception safety when a value cannot be built; and the README example.
- `tests/flat_set_test.cpp`: `insert`, `find`, and `erase`; transparent lookup with `std::string_view`; random access iterators; read-only elements and iterator/const_iterator equivalence; range insertion merging and dropping duplicates; transparent `erase` and `contains`; and allocation counts with a counting allocator.
- `tests/model_check_test.cpp`: with seed `20260101`, 100,000 random operations comparing `small_vector` with `std::vector`, `flat_map` with `std::map`, and `flat_set` with `std::set`.
- `tests/test_helpers.hpp` and `tests/test_helpers.cpp`: `counting_allocator`, `pinned_allocator` with an ownership map that records the allocator that allocated each block, and `ThrowOnNthCopy`.

A hidden benchmark in `tests/flat_map_test.cpp`, tagged `[.benchmark]`, prints lookup times for `flat_map` and `std::map`. It asserts nothing about the elapsed time and is excluded from the normal test run.
