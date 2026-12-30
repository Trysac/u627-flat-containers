# flat-containers

Node-based standard containers allocate one node per element, so small collections spend much of their time following pointers to reach memory. This library provides C++20 `small_vector`, `flat_map`, and `flat_set` with contiguous storage: `small_vector` keeps up to `N` elements inline without an allocation, and `flat_map` and `flat_set` keep sorted elements in contiguous arrays, with keys and values stored separately for `flat_map`.

## Installation

The library is not published in any package registry and has no install step. Add its source to a CMake project, from a checkout with `add_subdirectory` or directly with `FetchContent`:

```cmake
include(FetchContent)
FetchContent_Declare(
  flat_containers
  GIT_REPOSITORY https://github.com/Trysac/u627-flat-containers.git
  GIT_TAG main)
FetchContent_MakeAvailable(flat_containers)
target_link_libraries(your_target PRIVATE trysac::flat_containers)
```

Pin `GIT_TAG` to a commit for builds you want to repeat.

## Usage

```cpp
#include <functional>
#include <string>
#include <string_view>

#include <trysac/flat_containers/flat_map.hpp>

int main() {
  using namespace trysac::flat_containers;

  flat_map<std::string, int, std::less<>> stock{{"pear", 4}, {"apple", 7}};
  stock.insert_or_assign("fig", 2);
  const std::string_view wanted = "apple";
  return stock.find(wanted)->second() == 7 ? 0 : 1;
}
```

A `flat_map` iterator gives `first()` and `second()` as functions, because keys and values live in two arrays and there is no `std::pair` to refer to. Keys are read only. `bool` keys and values are refused at compile time, since `std::vector<bool>` has no contiguous elements to refer to.

## Public API

- `trysac::flat_containers::small_vector<T, N, Allocator>` stores up to `N` elements inline and grows to heap storage beyond that. It provides the usual `std::vector` interface, random access iterators, `is_inline()`, and `get_allocator()`. `at()` throws `std::out_of_range`; `reserve()` above `max_size()` throws `std::length_error`; allocation failures propagate as `std::bad_alloc`. Moving an inline vector moves its elements; moving a heap vector transfers its buffer. Moving or swapping between unequal non-propagating allocators does not transfer a block to an allocator that cannot free it.
- `trysac::flat_containers::flat_map<K, V, Compare, Allocator>` stores sorted keys and values in two contiguous arrays. It provides `insert`, `try_emplace`, `insert_or_assign`, `erase`, `find`, `contains`, `lower_bound`, `operator[]`, `at`, range insertion, `value_comp()`, and random access iterators. Lookup is transparent when the comparator is transparent, for example with `std::less<>`. Keys are read only through the iterator reference.
- `trysac::flat_containers::flat_set<T, Compare, Allocator>` stores sorted unique elements in a contiguous array. It provides `insert`, `erase`, `find`, `contains`, range insertion, and random access iterators whose elements are read only. Lookup is transparent when the comparator is transparent.
- `sorted_unique` constructs a `flat_map` from keys and values already in sorted order. With checking enabled in debug builds or with `checked = true`, the constructor throws `std::invalid_argument` if the sizes differ or if the keys are not strictly increasing. The messages used by the implementation are `flat_map(sorted_unique): keys and values sizes differ` and `flat_map(sorted_unique): keys not strictly increasing`.
- `flat_map` and `flat_set` do not provide `reserve` or `shrink_to_fit`.

Security notes are in [docs/SECURITY.md](docs/SECURITY.md).

## Iterator invalidation

The table also applies to references and pointers to elements.

| Operation | `small_vector` | `flat_map` and `flat_set` |
|---|---|---|
| Insertion that grows the storage | All | All |
| Insertion without growth | At and after the insertion point | At and after the insertion point; a range insertion: all |
| `erase` | At and after the erased element | At and after the erased element |
| `clear`, assignment | All | All |
| `reserve`, `shrink_to_fit` | All, when the storage changes | Not provided |
| Move construction, `swap` | All when either side is inline; none when both are on the heap | None, except `end()` |

## Exceptions

- `small_vector` leaves its elements unchanged when growing for `push_back` or `emplace_back` throws, unless the element type cannot be copied and its move constructor throws.
- A failed `try_emplace` in `flat_map` leaves the existing entries in place and keeps each key paired with its value. When an element throws while `flat_map` or `flat_set` is shifting the arrays, the container is left empty so that keys and values do not become mismatched.
- `at()` throws `std::out_of_range`; `small_vector::reserve()` throws `std::length_error` for a length above `max_size()`; allocation failures propagate as `std::bad_alloc`.

## Timing

`unit_tests "[.benchmark]"` prints lookup times against `std::map`. The normal test run leaves it out, no test asserts a time, and this page quotes no figures.

## How to verify

Run the full test suite and checks using the repository's gate script (requires CMake 3.29+, Ninja, clang 23, vcpkg):

```bash
cmake -P scripts/configure.cmake
cmake -P scripts/check.cmake
```

This runs unit tests, model checks (100,000 random operations with fixed seeds), coverage, clang-tidy, formatting, and documentation checks.
