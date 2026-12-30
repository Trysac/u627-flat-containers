/// @file
/// @brief `small_vector` with inline storage for up to `N` elements.
#pragma once

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace trysac::flat_containers {

/// @brief A contiguous container that stores up to `N` elements without dynamic allocation.
///
/// It has the usual interface of `std::vector` plus `is_inline()`. When the number of elements exceeds `N`, the
/// elements move to a heap buffer obtained from the allocator. Moving a `small_vector` moves the elements one by one
/// in inline mode and takes the buffer in heap mode.
///
/// Growing at the end has the strong exception guarantee: when an operation throws, the elements are unchanged. As in
/// `std::vector`, the exception is an element whose move constructor can throw and that cannot be copied. The other
/// operations leave a valid container with unspecified contents.
///
/// @tparam T Element type.
/// @tparam N Inline capacity; must be greater than zero.
/// @tparam Allocator Allocator type; its pointer type must be `T*`.
template <typename T, std::size_t N, typename Allocator = std::allocator<T>>
class small_vector {
  using traits = std::allocator_traits<Allocator>;

  static_assert(N > 0, "small_vector inline capacity must be positive");
  static_assert(std::is_same_v<typename traits::value_type, T>, "small_vector needs an allocator of T");
  static_assert(std::is_same_v<typename traits::pointer, T*>, "small_vector needs an allocator with plain pointers");

 public:
  /// @brief Element type.
  using value_type = T;
  /// @brief Allocator type.
  using allocator_type = Allocator;
  /// @brief Type of sizes and indexes.
  using size_type = std::size_t;
  /// @brief Type of the distance between two iterators.
  using difference_type = std::ptrdiff_t;
  /// @brief Reference to an element.
  using reference = T&;
  /// @brief Reference to a constant element.
  using const_reference = const T&;
  /// @brief Pointer to an element.
  using pointer = T*;
  /// @brief Pointer to a constant element.
  using const_pointer = const T*;
  /// @brief Contiguous iterator.
  using iterator = T*;
  /// @brief Contiguous iterator over constant elements.
  using const_iterator = const T*;
  /// @brief Iterator from the last element to the first.
  using reverse_iterator = std::reverse_iterator<iterator>;
  /// @brief Iterator over constant elements from the last element to the first.
  using const_reverse_iterator = std::reverse_iterator<const_iterator>;

  /// @brief Creates an empty vector in inline mode.
  small_vector() noexcept(std::is_nothrow_default_constructible_v<Allocator>) : small_vector(Allocator()) {}

  /// @brief Creates an empty vector in inline mode.
  /// @param alloc Allocator to copy.
  explicit small_vector(const Allocator& alloc) noexcept : data_(inline_ptr()), alloc_(alloc) {}

  /// @brief Creates a vector with `count` copies of `value`.
  /// @param count Number of elements.
  /// @param value Value to copy.
  /// @param alloc Allocator to copy.
  /// @throws std::length_error if `count` exceeds `max_size()`.
  explicit small_vector(size_type count, const T& value = T(), const Allocator& alloc = Allocator())
      : small_vector(alloc) {
    reserve(count);
    append_copies(count, value);
  }

  /// @brief Creates a vector with the elements of a range.
  /// @tparam InputIt Input iterator type; single-pass iterators are accepted.
  /// @param first Start of the range.
  /// @param last End of the range.
  /// @param alloc Allocator to copy.
  /// @throws std::length_error if the range is longer than `max_size()`.
  template <std::input_iterator InputIt>
  small_vector(InputIt first, InputIt last, const Allocator& alloc = Allocator()) : small_vector(alloc) {
    append_range(std::move(first), std::move(last));
  }

  /// @brief Creates a vector with the elements of a list.
  /// @param init Elements to copy.
  /// @param alloc Allocator to copy.
  small_vector(std::initializer_list<T> init, const Allocator& alloc = Allocator())
      : small_vector(init.begin(), init.end(), alloc) {}

  /// @brief Copies the elements of `other`.
  /// @param other Vector to copy.
  small_vector(const small_vector& other) : small_vector(traits::select_on_container_copy_construction(other.alloc_)) {
    reserve(other.size_);
    append_range(other.begin(), other.end());
  }

  /// @brief Moves the elements of `other`, which becomes empty and inline.
  /// @param other Vector to move from. In heap mode its buffer is taken and its iterators stay valid.
  small_vector(small_vector&& other) noexcept(std::is_nothrow_move_constructible_v<T>)
      : small_vector(std::as_const(other.alloc_)) {
    take(other);
  }

  /// @brief Destroys the elements and frees the heap buffer, if any.
  ~small_vector() {
    clear();
    release_heap();
  }

  /// @brief Replaces the elements with copies of those of `other`.
  /// @param other Vector to copy.
  /// @return This vector.
  small_vector& operator=(const small_vector& other) {
    if (this == &other) {
      return *this;
    }
    if constexpr (traits::propagate_on_container_copy_assignment::value) {
      if (!(alloc_ == other.alloc_)) {
        clear();
        release_heap();
      }
      alloc_ = other.alloc_;
    }
    assign(other.begin(), other.end());
    return *this;
  }

  /// @brief Replaces the elements with those of `other`, which becomes empty.
  /// @param other Vector to move from. Its heap buffer is taken when this vector's allocator can free it; otherwise
  /// the elements are moved one by one.
  /// @return This vector.
  small_vector& operator=(small_vector&& other) noexcept((traits::propagate_on_container_move_assignment::value ||
                                                          traits::is_always_equal::value) &&
                                                         std::is_nothrow_move_constructible_v<T>) {
    if (this == &other) {
      return *this;
    }
    clear();
    if constexpr (traits::propagate_on_container_move_assignment::value) {
      release_heap();
      alloc_ = std::move(other.alloc_);
      take(other);
    } else if constexpr (traits::is_always_equal::value) {
      release_heap();
      take(other);
    } else {
      if (alloc_ == other.alloc_) {
        release_heap();
        take(other);
      } else {
        // `other` holds this many elements already, so the length needs no check.
        if (other.size_ > capacity_) {
          reallocate(other.size_);
        }
        move_elements_from(other);
      }
    }
    return *this;
  }

  /// @brief Replaces the elements with those of a list.
  /// @param init Elements to copy.
  /// @return This vector.
  small_vector& operator=(std::initializer_list<T> init) {
    assign(init);
    return *this;
  }

  /// @brief Replaces the elements with `count` copies of `value`.
  /// @param count Number of elements.
  /// @param value Value to copy; it may be an element of this vector.
  /// @throws std::length_error if `count` exceeds `max_size()`.
  void assign(size_type count, const T& value) { replace_with_copies(count, copy_of(value)); }

  /// @brief Replaces the elements with those of a range.
  /// @tparam InputIt Input iterator type; single-pass iterators are accepted.
  /// @param first Start of the range, which must not be part of this vector.
  /// @param last End of the range.
  /// @throws std::length_error if the range is longer than `max_size()`.
  template <std::input_iterator InputIt>
  void assign(InputIt first, InputIt last) {
    clear();
    append_range(std::move(first), std::move(last));
  }

  /// @brief Replaces the elements with those of a list.
  /// @param init Elements to copy.
  void assign(std::initializer_list<T> init) { assign(init.begin(), init.end()); }

  /// @brief Returns a copy of the allocator.
  /// @return The allocator.
  [[nodiscard]] allocator_type get_allocator() const noexcept { return alloc_; }

  /// @brief Returns the element at `index` after checking the bounds.
  /// @param index Position of the element.
  /// @return The element.
  /// @throws std::out_of_range if `index >= size()`.
  [[nodiscard]] reference at(size_type index) {
    check_index(index);
    return *ptr_at(data_, index);
  }

  /// @brief Returns the element at `index` after checking the bounds.
  /// @param index Position of the element.
  /// @return The element.
  /// @throws std::out_of_range if `index >= size()`.
  [[nodiscard]] const_reference at(size_type index) const {
    check_index(index);
    return *ptr_at(data_, index);
  }

  /// @brief Returns the element at `index` without checking the bounds.
  /// @param index Position of the element; it must be less than `size()`.
  /// @return The element.
  [[nodiscard]] reference operator[](size_type index) noexcept { return *ptr_at(data_, index); }

  /// @brief Returns the element at `index` without checking the bounds.
  /// @param index Position of the element; it must be less than `size()`.
  /// @return The element.
  [[nodiscard]] const_reference operator[](size_type index) const noexcept { return *ptr_at(data_, index); }

  /// @brief Returns the first element of a vector that is not empty.
  /// @return The first element.
  [[nodiscard]] reference front() noexcept { return *data_; }

  /// @brief Returns the first element of a vector that is not empty.
  /// @return The first element.
  [[nodiscard]] const_reference front() const noexcept { return *data_; }

  /// @brief Returns the last element of a vector that is not empty.
  /// @return The last element.
  [[nodiscard]] reference back() noexcept { return *ptr_at(data_, size_ - 1); }

  /// @brief Returns the last element of a vector that is not empty.
  /// @return The last element.
  [[nodiscard]] const_reference back() const noexcept { return *ptr_at(data_, size_ - 1); }

  /// @brief Returns the address of the first element.
  /// @return Pointer to `size()` contiguous elements.
  [[nodiscard]] pointer data() noexcept { return data_; }

  /// @brief Returns the address of the first element.
  /// @return Pointer to `size()` contiguous elements.
  [[nodiscard]] const_pointer data() const noexcept { return data_; }

  /// @brief Returns an iterator to the first element.
  /// @return The start of the vector.
  [[nodiscard]] iterator begin() noexcept { return data_; }

  /// @brief Returns an iterator to the first element.
  /// @return The start of the vector.
  [[nodiscard]] const_iterator begin() const noexcept { return data_; }

  /// @brief Returns an iterator to the first element.
  /// @return The start of the vector.
  [[nodiscard]] const_iterator cbegin() const noexcept { return data_; }

  /// @brief Returns an iterator past the last element.
  /// @return The end of the vector.
  [[nodiscard]] iterator end() noexcept { return ptr_at(data_, size_); }

  /// @brief Returns an iterator past the last element.
  /// @return The end of the vector.
  [[nodiscard]] const_iterator end() const noexcept { return ptr_at(data_, size_); }

  /// @brief Returns an iterator past the last element.
  /// @return The end of the vector.
  [[nodiscard]] const_iterator cend() const noexcept { return ptr_at(data_, size_); }

  /// @brief Returns a reverse iterator to the last element.
  /// @return The start of the reversed vector.
  [[nodiscard]] reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }

  /// @brief Returns a reverse iterator to the last element.
  /// @return The start of the reversed vector.
  [[nodiscard]] const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }

  /// @brief Returns a reverse iterator to the last element.
  /// @return The start of the reversed vector.
  [[nodiscard]] const_reverse_iterator crbegin() const noexcept { return const_reverse_iterator(end()); }

  /// @brief Returns a reverse iterator before the first element.
  /// @return The end of the reversed vector.
  [[nodiscard]] reverse_iterator rend() noexcept { return reverse_iterator(begin()); }

  /// @brief Returns a reverse iterator before the first element.
  /// @return The end of the reversed vector.
  [[nodiscard]] const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }

  /// @brief Returns a reverse iterator before the first element.
  /// @return The end of the reversed vector.
  [[nodiscard]] const_reverse_iterator crend() const noexcept { return const_reverse_iterator(begin()); }

  /// @brief Tells whether the vector has no elements.
  /// @return `true` when `size()` is zero.
  [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

  /// @brief Returns the number of elements.
  /// @return The number of elements.
  [[nodiscard]] size_type size() const noexcept { return size_; }

  /// @brief Returns the largest number of elements a heap buffer can have.
  /// @return The limit of the allocator, and never more than `difference_type` can count.
  [[nodiscard]] size_type max_size() const noexcept {
    constexpr auto addressable = static_cast<size_type>(std::numeric_limits<difference_type>::max()) / sizeof(T);
    return std::min<size_type>(traits::max_size(alloc_), addressable);
  }

  /// @brief Returns the number of elements that fit without another allocation.
  /// @return The capacity, which is never less than `N`.
  [[nodiscard]] size_type capacity() const noexcept { return capacity_; }

  /// @brief Tells whether the elements are in the inline storage.
  /// @return `true` when no heap buffer is in use.
  [[nodiscard]] bool is_inline() const noexcept { return data_ == inline_ptr(); }

  /// @brief Makes room for at least `new_capacity` elements.
  /// @param new_capacity Number of elements to make room for.
  /// @throws std::length_error if `new_capacity` exceeds `max_size()`.
  void reserve(size_type new_capacity) {
    if (new_capacity > capacity_) {
      check_length(new_capacity);
      reallocate(new_capacity);
    }
  }

  /// @brief Frees unused capacity: returns to the inline storage when the elements fit in it.
  void shrink_to_fit() {
    if (is_inline()) {
      return;
    }
    if (size_ <= N) {
      transfer_elements(inline_ptr());
      adopt(inline_ptr(), N);
    } else if (size_ < capacity_) {
      reallocate(size_);
    }
  }

  /// @brief Destroys all the elements and keeps the capacity.
  void clear() noexcept { truncate(0); }

  /// @brief Inserts a copy of `value` before `pos`.
  /// @param pos Position to insert at.
  /// @param value Value to copy; it may be an element of this vector.
  /// @return Iterator to the new element.
  iterator insert(const_iterator pos, const T& value) { return emplace(pos, value); }

  /// @brief Moves `value` into a new element before `pos`.
  /// @param pos Position to insert at.
  /// @param value Value to move; it may be an element of this vector.
  /// @return Iterator to the new element.
  iterator insert(const_iterator pos, T&& value) { return emplace(pos, std::move(value)); }

  /// @brief Inserts `count` copies of `value` before `pos`.
  /// @param pos Position to insert at.
  /// @param count Number of copies.
  /// @param value Value to copy; it may be an element of this vector.
  /// @return Iterator to the first new element, or `pos` when `count` is zero.
  /// @throws std::length_error if the new size exceeds `max_size()`.
  iterator insert(const_iterator pos, size_type count, const T& value) {
    const size_type offset = offset_of(pos);
    const size_type old_size = size_;
    append_copies(count, copy_of(value));
    return rotate_tail(offset, old_size);
  }

  /// @brief Inserts the elements of a range before `pos`.
  /// @tparam InputIt Input iterator type; single-pass iterators are accepted.
  /// @param pos Position to insert at.
  /// @param first Start of the range, which must not be part of this vector.
  /// @param last End of the range.
  /// @return Iterator to the first new element, or `pos` when the range is empty.
  /// @throws std::length_error if the new size exceeds `max_size()`.
  template <std::input_iterator InputIt>
  iterator insert(const_iterator pos, InputIt first, InputIt last) {
    const size_type offset = offset_of(pos);
    const size_type old_size = size_;
    append_range(std::move(first), std::move(last));
    return rotate_tail(offset, old_size);
  }

  /// @brief Inserts the elements of a list before `pos`.
  /// @param pos Position to insert at.
  /// @param init Elements to copy.
  /// @return Iterator to the first new element, or `pos` when the list is empty.
  iterator insert(const_iterator pos, std::initializer_list<T> init) { return insert(pos, init.begin(), init.end()); }

  /// @brief Builds an element before `pos`.
  /// @tparam Args Types of the constructor arguments.
  /// @param pos Position to insert at.
  /// @param args Constructor arguments; they may refer to elements of this vector.
  /// @return Iterator to the new element.
  template <typename... Args>
  iterator emplace(const_iterator pos, Args&&... args) {
    const size_type offset = offset_of(pos);
    const size_type old_size = size_;
    emplace_back(std::forward<Args>(args)...);
    return rotate_tail(offset, old_size);
  }

  /// @brief Removes the element at `pos`.
  /// @param pos Element to remove.
  /// @return Iterator to the element after the removed one.
  iterator erase(const_iterator pos) { return erase(pos, std::next(pos)); }

  /// @brief Removes the elements of `[first, last)`.
  /// @param first First element to remove.
  /// @param last End of the elements to remove.
  /// @return Iterator to the element after the removed ones.
  iterator erase(const_iterator first, const_iterator last) {
    const size_type offset = offset_of(first);
    const size_type count = offset_of(last) - offset;
    T* const hole = ptr_at(data_, offset);
    if (count != 0) {
      std::move(ptr_at(hole, count), end(), hole);
      truncate(size_ - count);
    }
    return hole;
  }

  /// @brief Appends a copy of `value`.
  /// @param value Value to copy; it may be an element of this vector.
  void push_back(const T& value) { emplace_back(value); }

  /// @brief Appends an element moved from `value`.
  /// @param value Value to move; it may be an element of this vector.
  void push_back(T&& value) { emplace_back(std::move(value)); }

  /// @brief Builds an element at the end.
  /// @tparam Args Types of the constructor arguments.
  /// @param args Constructor arguments; they may refer to elements of this vector.
  /// @return The new element.
  /// @throws std::length_error if the vector already has `max_size()` elements.
  template <typename... Args>
  reference emplace_back(Args&&... args) {
    if (size_ == capacity_) {
      return emplace_back_growing(std::forward<Args>(args)...);
    }
    T* const slot = ptr_at(data_, size_);
    traits::construct(alloc_, slot, std::forward<Args>(args)...);
    ++size_;
    return *slot;
  }

  /// @brief Removes the last element of a vector that is not empty.
  void pop_back() noexcept { truncate(size_ - 1); }

  /// @brief Changes the number of elements; the new ones are value-initialized.
  /// @param count New number of elements.
  /// @throws std::length_error if `count` exceeds `max_size()`.
  void resize(size_type count) {
    if (count <= size_) {
      truncate(count);
    } else {
      append_copies(count - size_);
    }
  }

  /// @brief Changes the number of elements; the new ones are copies of `value`.
  /// @param count New number of elements.
  /// @param value Value to copy; it may be an element of this vector.
  /// @throws std::length_error if `count` exceeds `max_size()`.
  void resize(size_type count, const T& value) {
    if (count <= size_) {
      truncate(count);
    } else {
      append_copies(count - size_, copy_of(value));
    }
  }

  /// @brief Exchanges the elements with those of `other`.
  ///
  /// Two heap buffers are exchanged without touching the elements. In any other case elements are moved, and if a
  /// move throws both vectors stay valid with unspecified contents.
  ///
  /// @param other Vector to exchange with; its allocator must be equal to this one's unless allocators propagate on
  /// swap.
  void swap(small_vector& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
    if (this == &other) {
      return;
    }
    small_vector held(std::as_const(other.alloc_));
    held.take(other);
    if constexpr (traits::propagate_on_container_swap::value) {
      using std::swap;
      swap(alloc_, other.alloc_);
    }
    other.take(*this);
    take(held);
  }

  /// @brief Compares the elements of two vectors for equality.
  /// @param lhs Left vector.
  /// @param rhs Right vector.
  /// @return `true` when both have equal elements in the same order.
  friend bool operator==(const small_vector& lhs, const small_vector& rhs) {
    return std::equal(lhs.begin(), lhs.end(), rhs.begin(), rhs.end());
  }

  /// @brief Compares two vectors in lexicographical order.
  /// @param lhs Left vector.
  /// @param rhs Right vector.
  /// @return `true` when `lhs` goes before `rhs`.
  friend bool operator<(const small_vector& lhs, const small_vector& rhs) {
    return std::lexicographical_compare(lhs.begin(), lhs.end(), rhs.begin(), rhs.end());
  }

  /// @brief Compares two vectors in lexicographical order.
  /// @param lhs Left vector.
  /// @param rhs Right vector.
  /// @return `true` when `lhs` goes after `rhs`.
  friend bool operator>(const small_vector& lhs, const small_vector& rhs) { return rhs < lhs; }

  /// @brief Compares two vectors in lexicographical order.
  /// @param lhs Left vector.
  /// @param rhs Right vector.
  /// @return `true` when `lhs` does not go after `rhs`.
  friend bool operator<=(const small_vector& lhs, const small_vector& rhs) { return !(rhs < lhs); }

  /// @brief Compares two vectors in lexicographical order.
  /// @param lhs Left vector.
  /// @param rhs Right vector.
  /// @return `true` when `lhs` does not go before `rhs`.
  friend bool operator>=(const small_vector& lhs, const small_vector& rhs) { return !(lhs < rhs); }

 private:
  using storage_type = std::aligned_storage_t<N * sizeof(T), alignof(T)>;

  storage_type inline_storage_;
  T* data_ = nullptr;
  size_type size_ = 0;
  size_type capacity_ = N;
  [[no_unique_address]] Allocator alloc_;

  static T* ptr_at(T* base, size_type index) noexcept { return std::next(base, static_cast<difference_type>(index)); }
  static const T* ptr_at(const T* base, size_type index) noexcept {
    return std::next(base, static_cast<difference_type>(index));
  }

  T* inline_ptr() noexcept {
    void* const raw = &inline_storage_;
    return static_cast<T*>(raw);
  }
  [[nodiscard]] const T* inline_ptr() const noexcept {
    const void* const raw = &inline_storage_;
    return static_cast<const T*>(raw);
  }

  [[nodiscard]] size_type offset_of(const_iterator pos) const noexcept {
    return static_cast<size_type>(std::distance(cbegin(), pos));
  }

  void check_index(size_type index) const {
    if (index >= size_) {
      throw std::out_of_range("small_vector::at: index out of range");
    }
  }

  void check_length(size_type count) const {
    if (count > max_size()) {
      throw std::length_error("small_vector size exceeds max_size()");
    }
  }

  // The capacity to allocate when `extra` more elements do not fit: at least twice the current one, so that appending
  // elements one by one takes amortized constant time.
  [[nodiscard]] size_type grown_capacity(size_type extra) const {
    const size_type limit = max_size();
    if (size_ > limit || extra > limit - size_) {
      throw std::length_error("small_vector size exceeds max_size()");
    }
    const size_type doubled = capacity_ > limit / 2 ? limit : capacity_ * 2;
    return std::max(doubled, size_ + extra);
  }

  void make_room(size_type extra) {
    if (extra > capacity_ - size_) {
      reallocate(grown_capacity(extra));
    }
  }

  void destroy_first(T* base, size_type count) noexcept {
    while (count > 0) {
      --count;
      traits::destroy(alloc_, ptr_at(base, count));
    }
  }

  void truncate(size_type count) noexcept {
    while (size_ > count) {
      --size_;
      traits::destroy(alloc_, ptr_at(data_, size_));
    }
  }

  // Frees the heap buffer, whose elements are already destroyed, and returns to the empty inline state.
  void release_heap() noexcept {
    if (!is_inline()) {
      traits::deallocate(alloc_, data_, capacity_);
      reset();
    }
  }

  void reset() noexcept {
    data_ = inline_ptr();
    size_ = 0;
    capacity_ = N;
  }

  // Builds the current elements in `dest`. The elements stay where they are; when one throws, `dest` is left empty.
  void transfer_elements(T* dest) {
    size_type done = 0;
    try {
      for (; done < size_; ++done) {
        traits::construct(alloc_, ptr_at(dest, done), std::move_if_noexcept(*ptr_at(data_, done)));
      }
    } catch (...) {
      destroy_first(dest, done);
      throw;
    }
  }

  // Replaces the current buffer with `fresh`, which already has the `size_` elements.
  void adopt(T* fresh, size_type new_capacity) noexcept {
    destroy_first(data_, size_);
    if (!is_inline()) {
      traits::deallocate(alloc_, data_, capacity_);
    }
    data_ = fresh;
    capacity_ = new_capacity;
  }

  void reallocate(size_type new_capacity) {
    T* const fresh = traits::allocate(alloc_, new_capacity);
    try {
      transfer_elements(fresh);
    } catch (...) {
      traits::deallocate(alloc_, fresh, new_capacity);
      throw;
    }
    adopt(fresh, new_capacity);
  }

  // The new element is built before the others are touched, because the arguments may refer to one of them.
  template <typename... Args>
  reference emplace_back_growing(Args&&... args) {
    const size_type new_capacity = grown_capacity(1);
    T* const fresh = traits::allocate(alloc_, new_capacity);
    T* const slot = ptr_at(fresh, size_);
    try {
      traits::construct(alloc_, slot, std::forward<Args>(args)...);
      try {
        transfer_elements(fresh);
      } catch (...) {
        traits::destroy(alloc_, slot);
        throw;
      }
    } catch (...) {
      traits::deallocate(alloc_, fresh, new_capacity);
      throw;
    }
    adopt(fresh, new_capacity);
    ++size_;
    return *slot;
  }

  // Appends `count` elements built from `args`, or nothing when one throws. `args` must not refer to an element.
  template <typename... Args>
  void append_copies(size_type count, const Args&... args) {
    make_room(count);
    const size_type old_size = size_;
    try {
      for (; count > 0; --count) {
        emplace_back(args...);
      }
    } catch (...) {
      truncate(old_size);
      throw;
    }
  }

  // A copy that stays valid while the vector that may hold `value` changes.
  static T copy_of(const T& value) { return value; }

  // `value` must not be an element of this vector.
  void replace_with_copies(size_type count, const T& value) {
    clear();
    append_copies(count, value);
  }

  // Appends a range, or nothing when an element throws.
  template <typename InputIt>
  void append_range(InputIt first, InputIt last) {
    if constexpr (std::forward_iterator<InputIt>) {
      make_room(static_cast<size_type>(std::ranges::distance(first, last)));
    }
    const size_type old_size = size_;
    try {
      for (auto&& element : std::ranges::subrange(first, last)) {
        emplace_back(std::forward<decltype(element)>(element));
      }
    } catch (...) {
      truncate(old_size);
      throw;
    }
  }

  // Moves the elements appended after `old_size` to `offset`. Appending first keeps every element alive at all times.
  iterator rotate_tail(size_type offset, size_type old_size) {
    T* const target = ptr_at(data_, offset);
    std::rotate(target, ptr_at(data_, old_size), end());
    return target;
  }

  // Moves the elements of `other` to this empty vector, which has room for them.
  void move_elements_from(small_vector& other) {
    for (; size_ < other.size_; ++size_) {
      traits::construct(alloc_, ptr_at(data_, size_), std::move(*ptr_at(other.data_, size_)));
    }
    other.clear();
  }

  // Takes the contents of `other`. This vector is empty and inline, and its allocator can free the buffer of `other`.
  void take(small_vector& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
    if (other.is_inline()) {
      move_elements_from(other);
      return;
    }
    data_ = other.data_;
    size_ = other.size_;
    capacity_ = other.capacity_;
    other.reset();
  }
};

}  // namespace trysac::flat_containers
