# Security

## Threat model

The library performs no I/O, network operations, or logging. It manages memory and data access for `small_vector`, `flat_map`, and `flat_set`.

Defended against:

- Invalid input checked through `sorted_unique` when checking is enabled: wrong sizes or keys that are not strictly increasing throw `std::invalid_argument`.
- Out-of-range access through `at()`: it throws `std::out_of_range`.
- Requested sizes above `small_vector::max_size()`: `reserve()` throws `std::length_error`.
- Allocation failure: it propagates as `std::bad_alloc`.
- Allocator mismatch during `small_vector` move or swap: the container does not free a block through an allocator that did not allocate it.

Not defended against:

- Memory exhaustion from untrusted input: the containers grow as long as the allocator supplies memory, so callers must bound the amount of input they store.
- Unsorted `sorted_unique` data when checking is disabled: lookups on unsorted arrays give wrong answers.
- Iterator invalidation after insertion or erasure: callers must follow the invalidation table in the README.
- Unchecked indexing through `operator[]`, which is unchecked as in the standard library.
- Concurrent access from several threads without external synchronization.

## Risks and mitigations

- **Memory exhaustion**: limit the number of elements accepted from untrusted input. `small_vector` rejects lengths above `max_size()` with `std::length_error`; allocation failures propagate as `std::bad_alloc`.
- **Invalid sorted-unique data**: pass the data through the checked `sorted_unique` constructor when it was not sorted by the caller. Lookups rely on the sorted order.
- **Iterator invalidation**: insertion, erasure, assignment, and storage changes may invalidate iterators, references, and pointers; see the README table.
- **Out-of-bounds access**: `at()` is bounds-checked and throws `std::out_of_range`; `operator[]` is unchecked.
- **Allocator ownership**: `small_vector` keeps track of allocator identity when moving or swapping so that a heap block is not deallocated through a different allocator.

No secrets or sensitive data are logged because the library performs no logging.

## Reporting

Please report security issues privately to the maintainers.
