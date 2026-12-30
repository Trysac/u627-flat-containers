#pragma once

#include <array>
#include <cstddef>
#include <map>
#include <memory>
#include <stdexcept>
#include <type_traits>

namespace flat_containers_test {

/// @brief Allocator that counts allocations and deallocations.
template <typename T>
struct counting_allocator {
  using value_type = T;
  std::size_t* alloc_count;
  std::size_t* dealloc_count;

  counting_allocator(std::size_t& allocs, std::size_t& deallocs) : alloc_count(&allocs), dealloc_count(&deallocs) {}

  template <typename U>
  explicit counting_allocator(const counting_allocator<U>& other) noexcept
      : alloc_count(other.alloc_count), dealloc_count(other.dealloc_count) {}

  T* allocate(std::size_t n) {
    ++(*alloc_count);
    return std::allocator<T>{}.allocate(n);
  }

  void deallocate(T* p, std::size_t n) noexcept {
    ++(*dealloc_count);
    std::allocator<T>{}.deallocate(p, n);
  }

  template <typename U>
  bool operator==([[maybe_unused]] const counting_allocator<U>& other) const noexcept {
    return true;
  }
};

/// @brief Allocates a block and records the id it came from.
void* take_block(std::size_t bytes, int id, std::map<const void*, int>& owners);

/// @brief Frees a block, and counts a mistake when it came from another id.
void free_block(void* block, int id, std::map<const void*, int>& owners, int& mistakes) noexcept;

/// @brief Allocator with an identity: two are equal only when their ids are, and none propagates.
///
/// Every block remembers the id it came from, so freeing it through another id counts as a mistake.
template <typename T>
struct pinned_allocator {
  using value_type = T;
  using propagate_on_container_copy_assignment = std::false_type;
  using propagate_on_container_move_assignment = std::false_type;
  using propagate_on_container_swap = std::false_type;
  using is_always_equal = std::false_type;
  int id;
  std::map<const void*, int>* owners;
  int* mistakes;

  pinned_allocator(int identity, std::map<const void*, int>& blocks, int& wrong_frees)
      : id(identity), owners(&blocks), mistakes(&wrong_frees) {}

  template <typename U>
  explicit pinned_allocator(const pinned_allocator<U>& other) noexcept
      : id(other.id), owners(other.owners), mistakes(other.mistakes) {}

  T* allocate(std::size_t n) { return static_cast<T*>(take_block(n * sizeof(T), id, *owners)); }

  void deallocate(T* p, std::size_t /*n*/) noexcept { free_block(p, id, *owners, *mistakes); }

  template <typename U>
  bool operator==(const pinned_allocator<U>& other) const noexcept {
    return id == other.id;
  }
};

/// @brief Copyable type whose moves may throw, so growth copies it; it throws on the nth copy construction.
struct ThrowOnNthCopy {
  static int copy_count;
  static int throw_on;

  struct copy_counter {
    copy_counter() = default;
    copy_counter(const copy_counter& /*other*/) {
      ++copy_count;
      if (copy_count == throw_on) {
        throw std::runtime_error("ThrowOnNthCopy triggered");
      }
    }
    copy_counter(copy_counter&&) noexcept = default;
    copy_counter& operator=(const copy_counter&) = default;
    copy_counter& operator=(copy_counter&&) noexcept = default;
    ~copy_counter() = default;
  };

  // A move of a constant member copies it, so moving a ThrowOnNthCopy counts, and may throw, like a copy.
  std::array<const copy_counter, 1> counter{};
  int value;

  explicit ThrowOnNthCopy(int v = 0) : value(v) {}
};
static_assert(!std::is_nothrow_move_constructible_v<ThrowOnNthCopy>);

inline int ThrowOnNthCopy::copy_count = 0;
inline int ThrowOnNthCopy::throw_on = -1;

}  // namespace flat_containers_test
