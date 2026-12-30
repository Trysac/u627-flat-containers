# Architecture

## Overview

`flat-containers` provides three container types optimized for cache efficiency and minimal heap allocation:

- `trysac::flat_containers::small_vector<T, N, Allocator>`: a contiguous container with inline storage for up to `N` elements and heap storage beyond that. It meets the C++20 `std::random_access_iterator` concept and provides the usual `std::vector` interface plus `is_inline()`.
- `trysac::flat_containers::flat_map<K, V, Compare, Allocator>`: a sorted associative container that stores keys and values in two separate contiguous arrays. Lookup is O(log n) via binary search, insertion is O(n) because of shifting, but iteration and cache locality are excellent.
- `trysac::flat_containers::flat_set<T, Compare, Allocator>`: a sorted set backed by a contiguous vector; supports heterogeneous lookup with transparent comparators.

## Design decisions

- **Standard library only**: no external dependencies; templates are header-only.
- **Sorted-unique validation**: the `flat_map` constructor taking `sorted_unique_t` validates input in debug builds (or when `checked` is true) and throws `std::invalid_argument` if keys are not strictly increasing or if sizes differ.
- **Proxy iterators**: `flat_map` iterators yield a proxy reference (`basic_reference`) that provides `first()` and `second()` methods instead of the usual `.first`/`.second` members. This is because keys and values are stored in separate arrays, so a real `std::pair` reference cannot be formed. The iterator satisfies the C++20 random access iterator concept.
- **Exception safety**: when `small_vector` grows for `push_back` or `emplace_back` it builds the new block first, copying elements whose move constructor may throw, so a failure leaves the original unchanged. `flat_map` and `flat_set` empty themselves when an element throws while the arrays are being shifted: a half-shifted pair of arrays would match keys with the wrong values.
- **Allocators**: `small_vector` takes over a heap block only when the allocators are equal or the allocator propagates; otherwise it moves the elements one by one.
- **Model checking**: the test suite includes `model_check` tests that run 100,000 random operations with fixed seeds against `std::vector`, `std::map`, and `std::set` to ensure behavior parity.

## Limitations

- Iterators/references are invalidated by operations that reallocate (insertion beyond capacity) or shift elements (insert/erase in the middle). See README for a detailed table.
- Not thread-safe; external synchronization required for concurrent access.
- Hash-based containers (`unordered_map`, `unordered_set`) are out of scope.
- `flat_map` has no `std::pair` to refer to: write `it->second()`, not `it->second`.
- `flat_map` refuses `bool` keys and values, because `std::vector<bool>` has no real elements.
