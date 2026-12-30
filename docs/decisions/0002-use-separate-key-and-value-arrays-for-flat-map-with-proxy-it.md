# Use separate key and value arrays for flat_map with proxy iterators

Status: accepted (generated, pending human review)

## Context

The specification requires `flat_map` to store keys and values in two contiguous arrays for cache efficiency, but a standard pair-based iterator cannot provide references to both arrays simultaneously.

## Decision

Implement `flat_map` with two parallel `std::vector`s and provide C++20 random access iterators that dereference to a lightweight proxy object (`basic_reference`) exposing `first()` and `second()` methods.

## Consequences

Iterators satisfy the `std::random_access_iterator` concept and report `std::input_iterator_tag` to pre-C++20 algorithms, which expect a real reference. Users write `it->first()` and `it->second()`; keys are read only. The container remains compatible with standard algorithms that accept proxy references, and memory layout stays contiguous per array.
