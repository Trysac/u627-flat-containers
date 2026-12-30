/// @file
/// @brief `flat_map`, a sorted associative container that keeps its keys and values in two contiguous arrays.
#pragma once

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <numeric>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace trysac::flat_containers {

/// @brief Tag type that selects the constructor of `flat_map` for data that is already sorted and unique.
struct sorted_unique_t {
  /// @brief Creates the tag; use the constant `sorted_unique` instead.
  explicit sorted_unique_t() = default;
};

/// @brief Tag value that selects the constructor of `flat_map` for data that is already sorted and unique.
inline constexpr sorted_unique_t sorted_unique{};

/// @brief A map with unique keys, sorted by `Compare`, that keeps keys and values in two separate arrays.
///
/// A lookup is a binary search that reads only the array of keys. Inserting or removing one element moves the
/// elements after it, so it takes linear time; insert many elements with the range overload of `insert`.
///
/// Dereferencing an iterator gives a proxy object whose `first()` and `second()` return references to the key and to
/// the value. Any insertion or removal invalidates iterators and references.
///
/// When an insertion fails because memory runs out, or because a key or a value cannot be built, the map is unchanged.
/// When moving an element that is already in the map throws, the map becomes empty.
///
/// @tparam Key Key type; it cannot be `bool`.
/// @tparam T Mapped type; it cannot be `bool`.
/// @tparam Compare Strict weak ordering over keys. With a member type `is_transparent`, the lookup functions accept
/// any type that it can compare with a key.
/// @tparam Allocator Allocator for `std::pair<const Key, T>`, rebound for each array.
template <typename Key, typename T, typename Compare = std::less<Key>,
          typename Allocator = std::allocator<std::pair<const Key, T>>>
class flat_map {
  static_assert(!std::is_same_v<Key, bool> && !std::is_same_v<T, bool>,
                "flat_map needs contiguous arrays, which std::vector<bool> does not have");

  static constexpr bool transparent = requires { typename Compare::is_transparent; };

  template <bool Const>
  class basic_reference;
  template <bool Const>
  class basic_iterator;

 public:
  /// @brief Key type.
  using key_type = Key;
  /// @brief Mapped type.
  using mapped_type = T;
  /// @brief Pair of a key and a value.
  using value_type = std::pair<const Key, T>;
  /// @brief Type of the key comparison.
  using key_compare = Compare;
  /// @brief Allocator type given to the map.
  using allocator_type = Allocator;
  /// @brief Allocator type of the array of keys.
  using key_allocator_type = std::allocator_traits<Allocator>::template rebind_alloc<Key>;
  /// @brief Allocator type of the array of values.
  using mapped_allocator_type = std::allocator_traits<Allocator>::template rebind_alloc<T>;
  /// @brief Type of the array of keys.
  using key_container_type = std::vector<Key, key_allocator_type>;
  /// @brief Type of the array of values.
  using mapped_container_type = std::vector<T, mapped_allocator_type>;
  /// @brief Type of sizes.
  using size_type = std::size_t;
  /// @brief Type of the distance between two iterators.
  using difference_type = std::ptrdiff_t;
  /// @brief Proxy with access to a constant key and to its value.
  using reference = basic_reference<false>;
  /// @brief Proxy with access to a constant key and to its constant value.
  using const_reference = basic_reference<true>;
  /// @brief Random access iterator that can change values but not keys.
  using iterator = basic_iterator<false>;
  /// @brief Random access iterator over constant elements.
  using const_iterator = basic_iterator<true>;

  /// @brief Function object that compares two pairs by their keys.
  class value_compare {
   public:
    /// @brief Creates the comparison.
    /// @param comp Key comparison to use.
    explicit value_compare(Compare comp) : comp_(std::move(comp)) {}

    /// @brief Compares the keys of two pairs.
    /// @param lhs Left pair.
    /// @param rhs Right pair.
    /// @return `true` when the key of `lhs` goes before the key of `rhs`.
    bool operator()(const value_type& lhs, const value_type& rhs) const { return comp_(lhs.first, rhs.first); }

   private:
    Compare comp_;
  };

  /// @brief Creates an empty map.
  flat_map() : flat_map(Compare()) {}

  /// @brief Creates an empty map.
  /// @param comp Key comparison to use.
  /// @param alloc Allocator to rebind for the two arrays.
  explicit flat_map(const Compare& comp, const Allocator& alloc = Allocator())
      : keys_(key_allocator_type(alloc)), values_(mapped_allocator_type(alloc)), comp_(comp) {}

  /// @brief Takes two arrays that are already sorted by key and have no duplicate keys.
  ///
  /// The order is checked when `checked` is `true` and in builds without `NDEBUG`. In other builds, keys out of order
  /// give a map whose lookups are wrong.
  ///
  /// @param tag The constant `sorted_unique`.
  /// @param keys Keys in strictly increasing order.
  /// @param values Values in the order of their keys.
  /// @param checked Whether to check the order of the keys in every build.
  /// @param comp Key comparison to use.
  /// @param alloc Allocator to rebind for the two arrays.
  /// @throws std::invalid_argument if the sizes differ, or if the order is checked and the keys are not strictly
  /// increasing.
  flat_map([[maybe_unused]] sorted_unique_t tag, key_container_type keys, mapped_container_type values,
           bool checked = false, const Compare& comp = Compare(), const Allocator& alloc = Allocator())
      : keys_(std::move(keys), key_allocator_type(alloc)),
        values_(std::move(values), mapped_allocator_type(alloc)),
        comp_(comp) {
    if (keys_.size() != values_.size()) {
      throw std::invalid_argument("flat_map(sorted_unique): keys and values sizes differ");
    }
#ifndef NDEBUG
    checked = true;
#endif
    if (checked && !strictly_increasing()) {
      throw std::invalid_argument("flat_map(sorted_unique): keys not strictly increasing");
    }
  }

  /// @brief Creates a map with the elements of a range; the first of several equal keys wins.
  /// @tparam InputIt Input iterator type over pairs.
  /// @param first Start of the range.
  /// @param last End of the range.
  /// @param comp Key comparison to use.
  /// @param alloc Allocator to rebind for the two arrays.
  template <std::input_iterator InputIt>
  flat_map(InputIt first, InputIt last, const Compare& comp = Compare(), const Allocator& alloc = Allocator())
      : flat_map(comp, alloc) {
    insert(std::move(first), std::move(last));
  }

  /// @brief Creates a map with the elements of a list; the first of several equal keys wins.
  /// @param init Pairs to copy.
  /// @param comp Key comparison to use.
  /// @param alloc Allocator to rebind for the two arrays.
  flat_map(std::initializer_list<value_type> init, const Compare& comp = Compare(),
           const Allocator& alloc = Allocator())
      : flat_map(init.begin(), init.end(), comp, alloc) {}

  /// @brief Copies the elements of `other`.
  /// @param other Map to copy.
  flat_map(const flat_map& other) = default;

  /// @brief Takes the elements of `other`, which becomes empty.
  /// @param other Map to move from.
  flat_map(flat_map&& other) noexcept(std::is_nothrow_move_constructible_v<Compare>) = default;

  /// @brief Destroys the elements.
  ~flat_map() = default;

  /// @brief Replaces the elements with copies of those of `other`; this map becomes empty if a copy throws.
  /// @param other Map to copy.
  /// @return This map.
  flat_map& operator=(const flat_map& other) {
    if (this != &other) {
      clear_on_error([this, &other] {
        keys_ = other.keys_;
        values_ = other.values_;
        comp_ = other.comp_;
      });
    }
    return *this;
  }

  /// @brief Replaces the elements with those of `other`, which becomes empty.
  /// @param other Map to move from.
  /// @return This map.
  flat_map& operator=(flat_map&& other) noexcept(std::is_nothrow_move_assignable_v<key_container_type> &&
                                                 std::is_nothrow_move_assignable_v<mapped_container_type> &&
                                                 std::is_nothrow_move_assignable_v<Compare>) {
    if (this != &other) {
      clear();
      const clear_guard guard(other);
      keys_ = std::move(other.keys_);
      values_ = std::move(other.values_);
      comp_ = std::move(other.comp_);
    }
    return *this;
  }

  /// @brief Returns an iterator to the element with the lowest key.
  /// @return The start of the map.
  [[nodiscard]] iterator begin() noexcept { return iterator_at(0); }

  /// @brief Returns an iterator to the element with the lowest key.
  /// @return The start of the map.
  [[nodiscard]] const_iterator begin() const noexcept { return iterator_at(0); }

  /// @brief Returns an iterator to the element with the lowest key.
  /// @return The start of the map.
  [[nodiscard]] const_iterator cbegin() const noexcept { return iterator_at(0); }

  /// @brief Returns an iterator past the element with the highest key.
  /// @return The end of the map.
  [[nodiscard]] iterator end() noexcept { return iterator_at(size()); }

  /// @brief Returns an iterator past the element with the highest key.
  /// @return The end of the map.
  [[nodiscard]] const_iterator end() const noexcept { return iterator_at(size()); }

  /// @brief Returns an iterator past the element with the highest key.
  /// @return The end of the map.
  [[nodiscard]] const_iterator cend() const noexcept { return iterator_at(size()); }

  /// @brief Tells whether the map has no elements.
  /// @return `true` when `size()` is zero.
  [[nodiscard]] bool empty() const noexcept { return keys_.empty(); }

  /// @brief Returns the number of elements.
  /// @return The number of elements.
  [[nodiscard]] size_type size() const noexcept { return keys_.size(); }

  /// @brief Returns the largest number of elements that the two arrays can have.
  /// @return The lower limit of the two arrays.
  [[nodiscard]] size_type max_size() const noexcept {
    return std::min<size_type>(keys_.max_size(), values_.max_size());
  }

  /// @brief Inserts a copy of `value` when its key is not in the map.
  /// @param value Pair to copy.
  /// @return Iterator to the element with that key, and whether it was inserted.
  std::pair<iterator, bool> insert(const value_type& value) { return insert_unique(value.first, value.second); }

  /// @brief Inserts `value` when its key is not in the map. The key is copied and the mapped value is moved.
  /// @param value Pair to insert; it is not changed when the key is already in the map.
  /// @return Iterator to the element with that key, and whether it was inserted.
  std::pair<iterator, bool> insert(value_type&& value) {
    const Key& key = value.first;
    return insert_unique(key, std::move(value).second);
  }

  /// @brief Inserts the elements of a range whose keys are not in the map; the first of several equal keys wins.
  ///
  /// It sorts the new elements and merges them with the map once: `O(n log n + size())` for `n` new elements.
  ///
  /// @tparam InputIt Input iterator type over pairs or over elements of a `flat_map`.
  /// @param first Start of the range, which must not be part of this map.
  /// @param last End of the range.
  template <std::input_iterator InputIt>
  void insert(InputIt first, InputIt last) {
    key_container_type new_keys(keys_.get_allocator());
    mapped_container_type new_values(values_.get_allocator());
    for (auto&& item : std::ranges::subrange(first, last)) {
      if constexpr (requires { item.first(); }) {
        new_keys.push_back(item.first());
        new_values.push_back(item.second());
      } else {
        std::pair<Key, T> entry(std::forward<decltype(item)>(item));
        new_keys.push_back(std::move(entry.first));
        new_values.push_back(std::move(entry.second));
      }
    }
    if (!new_keys.empty()) {
      merge(new_keys, new_values);
    }
  }

  /// @brief Inserts the elements of a list whose keys are not in the map; the first of several equal keys wins.
  /// @param init Pairs to copy.
  void insert(std::initializer_list<value_type> init) { insert(init.begin(), init.end()); }

  /// @brief Builds a pair and inserts it when its key is not in the map.
  /// @tparam Args Types of the constructor arguments.
  /// @param args Constructor arguments of the pair.
  /// @return Iterator to the element with that key, and whether it was inserted.
  template <typename... Args>
  std::pair<iterator, bool> emplace(Args&&... args) {
    std::pair<Key, T> entry(std::forward<Args>(args)...);
    return insert_unique(std::move(entry.first), std::move(entry.second));
  }

  /// @brief Inserts a value built from `args` when `key` is not in the map; otherwise it does nothing.
  /// @tparam Args Types of the constructor arguments.
  /// @param key Key to copy.
  /// @param args Constructor arguments of the mapped value.
  /// @return Iterator to the element with that key, and whether it was inserted.
  template <typename... Args>
  std::pair<iterator, bool> try_emplace(const Key& key, Args&&... args) {
    return insert_unique(key, std::forward<Args>(args)...);
  }

  /// @brief Inserts a value built from `args` when `key` is not in the map; otherwise it does nothing.
  /// @tparam Args Types of the constructor arguments.
  /// @param key Key to move; it is not changed when it is already in the map.
  /// @param args Constructor arguments of the mapped value.
  /// @return Iterator to the element with that key, and whether it was inserted.
  template <typename... Args>
  std::pair<iterator, bool> try_emplace(Key&& key, Args&&... args) {
    return insert_unique(std::move(key), std::forward<Args>(args)...);
  }

  /// @brief Inserts a value, or assigns it to the element that already has `key`.
  /// @tparam M Type that can construct and be assigned to the mapped type.
  /// @param key Key to copy.
  /// @param value New value.
  /// @return Iterator to the element with that key, and whether it was inserted.
  template <typename M>
  std::pair<iterator, bool> insert_or_assign(const Key& key, M&& value) {
    return assign_unique(key, std::forward<M>(value));
  }

  /// @brief Inserts a value, or assigns it to the element that already has `key`.
  /// @tparam M Type that can construct and be assigned to the mapped type.
  /// @param key Key to move; it is not changed when it is already in the map.
  /// @param value New value.
  /// @return Iterator to the element with that key, and whether it was inserted.
  template <typename M>
  std::pair<iterator, bool> insert_or_assign(Key&& key, M&& value) {
    return assign_unique(std::move(key), std::forward<M>(value));
  }

  /// @brief Removes the element at `pos`.
  /// @param pos Element to remove.
  /// @return Iterator to the element after the removed one.
  iterator erase(const_iterator pos) { return erase(pos, pos + 1); }

  /// @brief Removes the elements of `[first, last)`.
  /// @param first First element to remove.
  /// @param last End of the elements to remove.
  /// @return Iterator to the element after the removed ones.
  iterator erase(const_iterator first, const_iterator last) {
    const auto from = static_cast<size_type>(first - cbegin());
    const auto to = static_cast<size_type>(last - cbegin());
    clear_on_error([this, from, to] {
      keys_.erase(nth(keys_, from), nth(keys_, to));
      values_.erase(nth(values_, from), nth(values_, to));
    });
    return iterator_at(from);
  }

  /// @brief Removes the element with `key`, if any.
  /// @param key Key to look for.
  /// @return The number of removed elements: zero or one.
  size_type erase(const Key& key) { return erase_key(key); }

  /// @brief Removes the elements whose key is equivalent to `key`.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return The number of removed elements.
  template <typename Q>
    requires(transparent && !std::is_convertible_v<const Q&, const_iterator>)
  size_type erase(const Q& key) {
    return erase_key(key);
  }

  /// @brief Removes all the elements.
  void clear() noexcept {
    keys_.clear();
    values_.clear();
  }

  /// @brief Looks for the element with `key`.
  /// @param key Key to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  [[nodiscard]] iterator find(const Key& key) { return iterator_at(find_index(key)); }

  /// @brief Looks for the element with `key`.
  /// @param key Key to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  [[nodiscard]] const_iterator find(const Key& key) const { return iterator_at(find_index(key)); }

  /// @brief Looks for an element whose key is equivalent to `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  template <typename Q>
    requires transparent
  [[nodiscard]] iterator find(const Q& key) {
    return iterator_at(find_index(key));
  }

  /// @brief Looks for an element whose key is equivalent to `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  template <typename Q>
    requires transparent
  [[nodiscard]] const_iterator find(const Q& key) const {
    return iterator_at(find_index(key));
  }

  /// @brief Tells whether the map has `key`.
  /// @param key Key to look for.
  /// @return `true` when an element has that key.
  [[nodiscard]] bool contains(const Key& key) const { return find_index(key) != size(); }

  /// @brief Tells whether the map has a key equivalent to `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return `true` when an element has such a key.
  template <typename Q>
    requires transparent
  [[nodiscard]] bool contains(const Q& key) const {
    return find_index(key) != size();
  }

  /// @brief Looks for the first element whose key does not go before `key`.
  /// @param key Key to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  [[nodiscard]] iterator lower_bound(const Key& key) { return iterator_at(lower_index(key)); }

  /// @brief Looks for the first element whose key does not go before `key`.
  /// @param key Key to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  [[nodiscard]] const_iterator lower_bound(const Key& key) const { return iterator_at(lower_index(key)); }

  /// @brief Looks for the first element whose key does not go before `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  template <typename Q>
    requires transparent
  [[nodiscard]] iterator lower_bound(const Q& key) {
    return iterator_at(lower_index(key));
  }

  /// @brief Looks for the first element whose key does not go before `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  template <typename Q>
    requires transparent
  [[nodiscard]] const_iterator lower_bound(const Q& key) const {
    return iterator_at(lower_index(key));
  }

  /// @brief Looks for the first element whose key goes after `key`.
  /// @param key Key to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  [[nodiscard]] iterator upper_bound(const Key& key) { return iterator_at(upper_index(key)); }

  /// @brief Looks for the first element whose key goes after `key`.
  /// @param key Key to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  [[nodiscard]] const_iterator upper_bound(const Key& key) const { return iterator_at(upper_index(key)); }

  /// @brief Looks for the first element whose key goes after `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  template <typename Q>
    requires transparent
  [[nodiscard]] iterator upper_bound(const Q& key) {
    return iterator_at(upper_index(key));
  }

  /// @brief Looks for the first element whose key goes after `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return Iterator to the element, or `end()` when there is none.
  template <typename Q>
    requires transparent
  [[nodiscard]] const_iterator upper_bound(const Q& key) const {
    return iterator_at(upper_index(key));
  }

  /// @brief Returns the value of `key`, after inserting a value-initialized one when there is none.
  /// @param key Key to copy.
  /// @return The value.
  T& operator[](const Key& key) { return try_emplace(key).first->second(); }

  /// @brief Returns the value of `key`, after inserting a value-initialized one when there is none.
  /// @param key Key to move.
  /// @return The value.
  T& operator[](Key&& key) { return try_emplace(std::move(key)).first->second(); }

  /// @brief Returns the value of `key`.
  /// @param key Key to look for.
  /// @return The value.
  /// @throws std::out_of_range if the map does not have the key.
  [[nodiscard]] T& at(const Key& key) { return *nth(values_, checked_index(key)); }

  /// @brief Returns the value of `key`.
  /// @param key Key to look for.
  /// @return The value.
  /// @throws std::out_of_range if the map does not have the key.
  [[nodiscard]] const T& at(const Key& key) const { return *nth(values_, checked_index(key)); }

  /// @brief Returns a copy of the key comparison.
  /// @return The key comparison.
  [[nodiscard]] key_compare key_comp() const { return comp_; }

  /// @brief Returns a comparison of pairs by key.
  /// @return The pair comparison.
  [[nodiscard]] value_compare value_comp() const { return value_compare(comp_); }

  /// @brief Returns a copy of the allocator.
  /// @return The allocator.
  [[nodiscard]] allocator_type get_allocator() const noexcept { return allocator_type(keys_.get_allocator()); }

 private:
  // A pair of references, so that it converts to `value_type` as every pair of references does.
  template <bool Const>
  class basic_reference : public std::pair<const Key&, std::conditional_t<Const, const T&, T&>> {
    using mapped_reference = std::conditional_t<Const, const T&, T&>;
    using pair_type = std::pair<const Key&, mapped_reference>;

   public:
    basic_reference(const Key& key, mapped_reference value) noexcept : pair_type(key, value) {}

    [[nodiscard]] const Key& first() const noexcept { return pair_type::first; }
    [[nodiscard]] mapped_reference second() const noexcept { return pair_type::second; }

    // Lets an iterator, whose `operator->` returns this object, give access to `first()` and `second()`.
    const basic_reference* operator->() const noexcept { return this; }
  };

  template <bool Const>
  class basic_iterator {
    using mapped_pointer = std::conditional_t<Const, const T*, T*>;

   public:
    using iterator_concept = std::random_access_iterator_tag;
    using iterator_category = std::input_iterator_tag;
    using value_type = flat_map::value_type;
    using difference_type = std::ptrdiff_t;
    using reference = basic_reference<Const>;
    using pointer = reference;

    basic_iterator() = default;
    basic_iterator(const Key* key, mapped_pointer value) noexcept : key_(key), value_(value) {}

    // An iterator converts to a constant iterator, not the other way round.
    explicit(false) basic_iterator(const basic_iterator<!Const>& other) noexcept
      requires Const
        : key_(other.key_), value_(other.value_) {}

    reference operator*() const noexcept { return {*key_, *value_}; }
    pointer operator->() const noexcept { return **this; }
    reference operator[](difference_type offset) const noexcept { return *(*this + offset); }

    basic_iterator& operator+=(difference_type offset) noexcept {
      key_ = std::next(key_, offset);
      value_ = std::next(value_, offset);
      return *this;
    }
    basic_iterator& operator-=(difference_type offset) noexcept { return *this += -offset; }
    basic_iterator& operator++() noexcept { return *this += 1; }
    basic_iterator& operator--() noexcept { return *this += -1; }
    basic_iterator operator++(int) noexcept {
      basic_iterator before = *this;
      ++*this;
      return before;
    }
    basic_iterator operator--(int) noexcept {
      basic_iterator before = *this;
      --*this;
      return before;
    }

    friend basic_iterator operator+(basic_iterator pos, difference_type offset) noexcept { return pos += offset; }
    friend basic_iterator operator+(difference_type offset, basic_iterator pos) noexcept { return pos += offset; }
    friend basic_iterator operator-(basic_iterator pos, difference_type offset) noexcept { return pos -= offset; }
    friend difference_type operator-(const basic_iterator& lhs, const basic_iterator& rhs) noexcept {
      return std::distance(rhs.key_, lhs.key_);
    }
    friend bool operator==(const basic_iterator& lhs, const basic_iterator& rhs) noexcept {
      return lhs.key_ == rhs.key_;
    }
    friend std::strong_ordering operator<=>(const basic_iterator& lhs, const basic_iterator& rhs) noexcept {
      return std::compare_three_way{}(lhs.key_, rhs.key_);
    }

   private:
    friend class basic_iterator<!Const>;

    const Key* key_ = nullptr;
    mapped_pointer value_ = nullptr;
  };

  // Empties a map at the end of a scope.
  class clear_guard {
   public:
    explicit clear_guard(flat_map& map) noexcept : map_(&map) {}
    clear_guard(const clear_guard&) = delete;
    clear_guard(clear_guard&&) = delete;
    clear_guard& operator=(const clear_guard&) = delete;
    clear_guard& operator=(clear_guard&&) = delete;
    ~clear_guard() { map_->clear(); }

   private:
    flat_map* map_;
  };

  key_container_type keys_;
  mapped_container_type values_;
  [[no_unique_address]] Compare comp_;

  template <typename Container>
  static auto nth(Container& container, size_type index) noexcept {
    return std::next(container.begin(), static_cast<difference_type>(index));
  }

  // Runs a change of both arrays. When it throws half-way the arrays may not match, so the map is emptied.
  template <typename Change>
  void clear_on_error(const Change& change) {
    try {
      change();
    } catch (...) {
      clear();
      throw;
    }
  }

  [[nodiscard]] iterator iterator_at(size_type index) noexcept {
    const auto offset = static_cast<difference_type>(index);
    return {std::next(std::as_const(keys_).data(), offset), std::next(values_.data(), offset)};
  }
  [[nodiscard]] const_iterator iterator_at(size_type index) const noexcept {
    const auto offset = static_cast<difference_type>(index);
    return {std::next(keys_.data(), offset), std::next(values_.data(), offset)};
  }

  [[nodiscard]] bool strictly_increasing() const {
    return std::adjacent_find(keys_.begin(), keys_.end(),
                              [this](const Key& lhs, const Key& rhs) { return !comp_(lhs, rhs); }) == keys_.end();
  }

  template <typename Q>
  [[nodiscard]] size_type lower_index(const Q& key) const {
    return static_cast<size_type>(
        std::distance(keys_.begin(), std::lower_bound(keys_.begin(), keys_.end(), key, std::cref(comp_))));
  }

  template <typename Q>
  [[nodiscard]] size_type upper_index(const Q& key) const {
    return static_cast<size_type>(
        std::distance(keys_.begin(), std::upper_bound(keys_.begin(), keys_.end(), key, std::cref(comp_))));
  }

  // Whether the element at `index`, a result of `lower_index(key)`, has a key equivalent to `key`.
  template <typename Q>
  [[nodiscard]] bool holds(size_type index, const Q& key) const {
    return index != size() && !comp_(key, *nth(keys_, index));
  }

  template <typename Q>
  [[nodiscard]] size_type find_index(const Q& key) const {
    const size_type index = lower_index(key);
    return holds(index, key) ? index : size();
  }

  [[nodiscard]] size_type checked_index(const Key& key) const {
    const size_type index = find_index(key);
    if (index == size()) {
      throw std::out_of_range("flat_map::at: key not found");
    }
    return index;
  }

  template <typename Q>
  size_type erase_key(const Q& key) {
    const size_type from = lower_index(key);
    const size_type to = upper_index(key);
    erase(iterator_at(from), iterator_at(to));
    return to - from;
  }

  template <typename K, typename... Args>
  std::pair<iterator, bool> insert_unique(K&& key, Args&&... args) {
    const size_type index = lower_index(key);
    if (holds(index, key)) {
      return {iterator_at(index), false};
    }
    insert_at(index, std::forward<K>(key), std::forward<Args>(args)...);
    return {iterator_at(index), true};
  }

  template <typename K, typename M>
  std::pair<iterator, bool> assign_unique(K&& key, M&& value) {
    const size_type index = lower_index(key);
    if (holds(index, key)) {
      *nth(values_, index) = std::forward<M>(value);
      return {iterator_at(index), false};
    }
    insert_at(index, std::forward<K>(key), std::forward<M>(value));
    return {iterator_at(index), true};
  }

  // Everything that can fail for lack of memory happens before the first change. The arguments may refer to elements
  // of this map, so the new key and value are built first.
  template <typename K, typename... Args>
  void insert_at(size_type index, K&& key, Args&&... args) {
    T new_value(std::forward<Args>(args)...);
    Key new_key(std::forward<K>(key));
    make_room(keys_);
    make_room(values_);
    clear_on_error([this, index, &new_key, &new_value] {
      keys_.insert(nth(keys_, index), std::move(new_key));
      values_.insert(nth(values_, index), std::move(new_value));
    });
  }

  template <typename Container>
  static void make_room(Container& container) {
    constexpr size_type first_capacity = 4;
    if (container.size() == container.capacity()) {
      container.reserve(std::max(first_capacity, container.size() * 2));
    }
  }

  // Merges new elements in any order. Existing elements win over new ones, and earlier new ones over later ones.
  void merge(key_container_type& new_keys, mapped_container_type& new_values) {
    using index_allocator = std::allocator_traits<Allocator>::template rebind_alloc<size_type>;
    std::vector<size_type, index_allocator> order(new_keys.size(), index_allocator(keys_.get_allocator()));
    std::iota(order.begin(), order.end(), size_type{0});
    std::sort(order.begin(), order.end(), [this, &new_keys](size_type lhs, size_type rhs) {
      const Key& lhs_key = *nth(new_keys, lhs);
      const Key& rhs_key = *nth(new_keys, rhs);
      return comp_(lhs_key, rhs_key) || (!comp_(rhs_key, lhs_key) && lhs < rhs);
    });

    key_container_type merged_keys(keys_.get_allocator());
    mapped_container_type merged_values(values_.get_allocator());
    merged_keys.reserve(size() + new_keys.size());
    merged_values.reserve(size() + new_keys.size());
    const auto move_entry = [&merged_keys, &merged_values](auto& keys, auto& values, size_type index) {
      merged_keys.push_back(std::move(*nth(keys, index)));
      merged_values.push_back(std::move(*nth(values, index)));
    };

    clear_on_error([&, this] {
      size_type next_old = 0;
      for (const size_type index : order) {
        const Key& key = *nth(new_keys, index);
        for (; next_old != size() && comp_(*nth(keys_, next_old), key); ++next_old) {
          move_entry(keys_, values_, next_old);
        }
        const bool repeated = !merged_keys.empty() && !comp_(merged_keys.back(), key);
        if (!repeated && !holds(next_old, key)) {
          move_entry(new_keys, new_values, index);
        }
      }
      for (; next_old != size(); ++next_old) {
        move_entry(keys_, values_, next_old);
      }
    });
    keys_.swap(merged_keys);
    values_.swap(merged_values);
  }
};

}  // namespace trysac::flat_containers
