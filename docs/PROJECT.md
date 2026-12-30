# Project record

## Objective

small_vector, flat_map, and flat_set for C++20 with contiguous memory, exception guarantees, and tests against the standard library.

## Scope

- In scope: `small_vector<T, N>` with inline storage for up to `N` elements, vector-like operations, `is_inline()`, move semantics, and a strong guarantee when a copy throws during growth; `flat_map` with separate contiguous key and value arrays, `insert`, `try_emplace`, `insert_or_assign`, `erase`, `find`, `lower_bound`, `operator[]`, transparent lookup, and `sorted_unique` validation; `flat_set` with contiguous sorted storage, transparent lookup, range insertion, and read-only elements; random access iterators meeting `std::random_access_iterator`; linearithmic bulk insertion; and model tests against `std::vector`, `std::map`, and `std::set`.
- Out of scope: stable references and iterators after insertion, use from several threads without external synchronization, hash tables, and dependencies outside the C++ standard library.

## Timeline

| Date | Event                                                 |
| ---- | ----------------------------------------------------- |
| 2026 | Repository created from the factory utility template. |

## Effort metrics

Measured values only; a value that has not been measured stays "pending measurement".

| Metric                  | Value               |
| ----------------------- | ------------------- |
| Tokens (input / output) | 9572571 / 291570    |
| Hours (human)           | pending measurement |
| Cost (USD)              | 0.4010              |
