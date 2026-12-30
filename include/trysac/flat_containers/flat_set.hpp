/// @file
/// @brief `flat_set`, a sorted container of unique keys in one contiguous array.
#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <ranges>
#include <type_traits>
#include <utility>
#include <vector>

namespace trysac::flat_containers {

/// @brief A set of unique keys, sorted by `Compare`, in one contiguous array.
///
/// A lookup is a binary search. Inserting or removing one key moves the keys after it, so it takes linear time; insert
/// many keys with the range overload of `insert`. Any insertion or removal invalidates iterators and references.
///
/// When an insertion fails because memory runs out, or because a key cannot be copied, the set is unchanged. When
/// moving a key that is already in the set throws, the set becomes empty.
///
/// @tparam Key Key type; it cannot be `bool`.
/// @tparam Compare Strict weak ordering over keys. With a member type `is_transparent`, the lookup functions accept
/// any type that it can compare with a key.
/// @tparam Allocator Allocator of keys.
template <typename Key, typename Compare = std::less<Key>, typename Allocator = std::allocator<Key>>
class flat_set {
  static_assert(!std::is_same_v<Key, bool>, "flat_set needs a contiguous array, which std::vector<bool> does not have");

  static constexpr bool transparent = requires { typename Compare::is_transparent; };

  using container_type = std::vector<Key, Allocator>;

 public:
  /// @brief Key type.
  using key_type = Key;
  /// @brief Element type, the same as the key type.
  using value_type = Key;
  /// @brief Type of the key comparison.
  using key_compare = Compare;
  /// @brief Type of the element comparison, the same as the key comparison.
  using value_compare = Compare;
  /// @brief Allocator type.
  using allocator_type = Allocator;
  /// @brief Type of sizes.
  using size_type = std::size_t;
  /// @brief Type of the distance between two iterators.
  using difference_type = std::ptrdiff_t;
  /// @brief Reference to a key, which cannot be changed in place.
  using reference = const Key&;
  /// @brief Reference to a key, which cannot be changed in place.
  using const_reference = const Key&;
  /// @brief Pointer to a key, which cannot be changed in place.
  using pointer = const Key*;
  /// @brief Pointer to a key, which cannot be changed in place.
  using const_pointer = const Key*;
  /// @brief Random access iterator over constant keys.
  using const_iterator = container_type::const_iterator;
  /// @brief Random access iterator over constant keys.
  using iterator = const_iterator;
  /// @brief Iterator over constant keys from the highest to the lowest.
  using const_reverse_iterator = std::reverse_iterator<const_iterator>;
  /// @brief Iterator over constant keys from the highest to the lowest.
  using reverse_iterator = const_reverse_iterator;

  /// @brief Creates an empty set.
  flat_set() : flat_set(Compare()) {}

  /// @brief Creates an empty set.
  /// @param comp Key comparison to use.
  /// @param alloc Allocator to copy.
  explicit flat_set(const Compare& comp, const Allocator& alloc = Allocator()) : data_(alloc), comp_(comp) {}

  /// @brief Creates a set with the keys of a range; the first of several equivalent keys wins.
  /// @tparam InputIt Input iterator type.
  /// @param first Start of the range.
  /// @param last End of the range.
  /// @param comp Key comparison to use.
  /// @param alloc Allocator to copy.
  template <std::input_iterator InputIt>
  flat_set(InputIt first, InputIt last, const Compare& comp = Compare(), const Allocator& alloc = Allocator())
      : flat_set(comp, alloc) {
    insert(std::move(first), std::move(last));
  }

  /// @brief Creates a set with the keys of a list; the first of several equivalent keys wins.
  /// @param init Keys to copy.
  /// @param comp Key comparison to use.
  /// @param alloc Allocator to copy.
  flat_set(std::initializer_list<Key> init, const Compare& comp = Compare(), const Allocator& alloc = Allocator())
      : flat_set(init.begin(), init.end(), comp, alloc) {}

  /// @brief Copies the keys of `other`.
  /// @param other Set to copy.
  flat_set(const flat_set& other) = default;

  /// @brief Takes the keys of `other`, which becomes empty.
  /// @param other Set to move from.
  flat_set(flat_set&& other) noexcept(std::is_nothrow_move_constructible_v<Compare>) = default;

  /// @brief Destroys the keys.
  ~flat_set() = default;

  /// @brief Replaces the keys with copies of those of `other`; this set becomes empty if a copy throws.
  /// @param other Set to copy.
  /// @return This set.
  flat_set& operator=(const flat_set& other) {
    if (this != &other) {
      clear_on_error([this, &other] {
        data_ = other.data_;
        comp_ = other.comp_;
      });
    }
    return *this;
  }

  /// @brief Replaces the keys with those of `other`, which becomes empty.
  /// @param other Set to move from.
  /// @return This set.
  flat_set& operator=(flat_set&& other) noexcept(std::is_nothrow_move_assignable_v<container_type> &&
                                                 std::is_nothrow_move_assignable_v<Compare>) {
    if (this != &other) {
      clear();
      const clear_guard guard(other);
      data_ = std::move(other.data_);
      comp_ = std::move(other.comp_);
    }
    return *this;
  }

  /// @brief Returns an iterator to the lowest key.
  /// @return The start of the set.
  [[nodiscard]] const_iterator begin() const noexcept { return data_.begin(); }

  /// @brief Returns an iterator to the lowest key.
  /// @return The start of the set.
  [[nodiscard]] const_iterator cbegin() const noexcept { return data_.begin(); }

  /// @brief Returns an iterator past the highest key.
  /// @return The end of the set.
  [[nodiscard]] const_iterator end() const noexcept { return data_.end(); }

  /// @brief Returns an iterator past the highest key.
  /// @return The end of the set.
  [[nodiscard]] const_iterator cend() const noexcept { return data_.end(); }

  /// @brief Returns a reverse iterator to the highest key.
  /// @return The start of the reversed set.
  [[nodiscard]] const_reverse_iterator rbegin() const noexcept { return data_.rbegin(); }

  /// @brief Returns a reverse iterator to the highest key.
  /// @return The start of the reversed set.
  [[nodiscard]] const_reverse_iterator crbegin() const noexcept { return data_.rbegin(); }

  /// @brief Returns a reverse iterator before the lowest key.
  /// @return The end of the reversed set.
  [[nodiscard]] const_reverse_iterator rend() const noexcept { return data_.rend(); }

  /// @brief Returns a reverse iterator before the lowest key.
  /// @return The end of the reversed set.
  [[nodiscard]] const_reverse_iterator crend() const noexcept { return data_.rend(); }

  /// @brief Tells whether the set has no keys.
  /// @return `true` when `size()` is zero.
  [[nodiscard]] bool empty() const noexcept { return data_.empty(); }

  /// @brief Returns the number of keys.
  /// @return The number of keys.
  [[nodiscard]] size_type size() const noexcept { return data_.size(); }

  /// @brief Returns the largest number of keys that the array can have.
  /// @return The limit of the array.
  [[nodiscard]] size_type max_size() const noexcept { return data_.max_size(); }

  /// @brief Inserts a copy of `key` when the set does not have it.
  /// @param key Key to copy.
  /// @return Iterator to the key in the set, and whether it was inserted.
  std::pair<iterator, bool> insert(const Key& key) { return insert_unique(key); }

  /// @brief Inserts `key` when the set does not have it.
  /// @param key Key to move; it is not changed when the set already has it.
  /// @return Iterator to the key in the set, and whether it was inserted.
  std::pair<iterator, bool> insert(Key&& key) { return insert_unique(std::move(key)); }

  /// @brief Inserts the keys of a range that are not in the set; the first of several equivalent keys wins.
  ///
  /// It sorts the new keys and merges them with the set once: `O(n log n + size())` for `n` new keys.
  ///
  /// @tparam InputIt Input iterator type.
  /// @param first Start of the range.
  /// @param last End of the range.
  template <std::input_iterator InputIt>
  void insert(InputIt first, InputIt last) {
    container_type added(data_.get_allocator());
    for (auto&& key : std::ranges::subrange(first, last)) {
      added.emplace_back(std::forward<decltype(key)>(key));
    }
    if (added.empty()) {
      return;
    }
    std::stable_sort(added.begin(), added.end(), std::cref(comp_));
    const auto repeated = [this](const Key& lhs, const Key& rhs) { return !comp_(lhs, rhs); };
    added.erase(std::unique(added.begin(), added.end(), repeated), added.end());

    container_type merged(data_.get_allocator());
    merged.reserve(data_.size() + added.size());
    clear_on_error([this, &added, &merged] {
      // For equivalent keys `set_union` takes the one of the first range, which is the one already in the set.
      std::set_union(std::make_move_iterator(data_.begin()), std::make_move_iterator(data_.end()),
                     std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()),
                     std::back_inserter(merged), std::cref(comp_));
    });
    data_.swap(merged);
  }

  /// @brief Inserts the keys of a list that are not in the set; the first of several equivalent keys wins.
  /// @param init Keys to copy.
  void insert(std::initializer_list<Key> init) { insert(init.begin(), init.end()); }

  /// @brief Removes the key at `pos`.
  /// @param pos Key to remove.
  /// @return Iterator to the key after the removed one.
  iterator erase(const_iterator pos) { return erase(pos, std::next(pos)); }

  /// @brief Removes the keys of `[first, last)`.
  /// @param first First key to remove.
  /// @param last End of the keys to remove.
  /// @return Iterator to the key after the removed ones.
  iterator erase(const_iterator first, const_iterator last) {
    const difference_type offset = std::distance(cbegin(), first);
    clear_on_error([this, first, last] { data_.erase(first, last); });
    return std::next(cbegin(), offset);
  }

  /// @brief Removes `key`, if the set has it.
  /// @param key Key to look for.
  /// @return The number of removed keys: zero or one.
  size_type erase(const Key& key) { return erase_key(key); }

  /// @brief Removes the keys equivalent to `key`.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return The number of removed keys.
  template <typename Q>
    requires(transparent && !std::is_convertible_v<const Q&, const_iterator>)
  size_type erase(const Q& key) {
    return erase_key(key);
  }

  /// @brief Removes all the keys.
  void clear() noexcept { data_.clear(); }

  /// @brief Looks for `key`.
  /// @param key Key to look for.
  /// @return Iterator to the key, or `end()` when there is none.
  [[nodiscard]] const_iterator find(const Key& key) const { return find_key(key); }

  /// @brief Looks for a key equivalent to `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return Iterator to the key, or `end()` when there is none.
  template <typename Q>
    requires transparent
  [[nodiscard]] const_iterator find(const Q& key) const {
    return find_key(key);
  }

  /// @brief Tells whether the set has `key`.
  /// @param key Key to look for.
  /// @return `true` when the set has the key.
  [[nodiscard]] bool contains(const Key& key) const { return find_key(key) != end(); }

  /// @brief Tells whether the set has a key equivalent to `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return `true` when the set has such a key.
  template <typename Q>
    requires transparent
  [[nodiscard]] bool contains(const Q& key) const {
    return find_key(key) != end();
  }

  /// @brief Looks for the first key that does not go before `key`.
  /// @param key Key to look for.
  /// @return Iterator to the key, or `end()` when there is none.
  [[nodiscard]] const_iterator lower_bound(const Key& key) const { return lower(key); }

  /// @brief Looks for the first key that does not go before `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return Iterator to the key, or `end()` when there is none.
  template <typename Q>
    requires transparent
  [[nodiscard]] const_iterator lower_bound(const Q& key) const {
    return lower(key);
  }

  /// @brief Looks for the first key that goes after `key`.
  /// @param key Key to look for.
  /// @return Iterator to the key, or `end()` when there is none.
  [[nodiscard]] const_iterator upper_bound(const Key& key) const { return upper(key); }

  /// @brief Looks for the first key that goes after `key`, without building a key.
  /// @tparam Q Type that `Compare` can compare with a key.
  /// @param key Value to look for.
  /// @return Iterator to the key, or `end()` when there is none.
  template <typename Q>
    requires transparent
  [[nodiscard]] const_iterator upper_bound(const Q& key) const {
    return upper(key);
  }

  /// @brief Returns a copy of the key comparison.
  /// @return The key comparison.
  [[nodiscard]] key_compare key_comp() const { return comp_; }

  /// @brief Returns a copy of the element comparison.
  /// @return The element comparison.
  [[nodiscard]] value_compare value_comp() const { return comp_; }

  /// @brief Returns a copy of the allocator.
  /// @return The allocator.
  [[nodiscard]] allocator_type get_allocator() const noexcept { return data_.get_allocator(); }

 private:
  // Empties a set at the end of a scope.
  class clear_guard {
   public:
    explicit clear_guard(flat_set& set) noexcept : set_(&set) {}
    clear_guard(const clear_guard&) = delete;
    clear_guard(clear_guard&&) = delete;
    clear_guard& operator=(const clear_guard&) = delete;
    clear_guard& operator=(clear_guard&&) = delete;
    ~clear_guard() { set_->clear(); }

   private:
    flat_set* set_;
  };

  container_type data_;
  [[no_unique_address]] Compare comp_;

  // Runs a change of the array. When it throws half-way some keys may be moved from, so the set is emptied.
  template <typename Change>
  void clear_on_error(const Change& change) {
    try {
      change();
    } catch (...) {
      clear();
      throw;
    }
  }

  template <typename Q>
  [[nodiscard]] const_iterator lower(const Q& key) const {
    return std::lower_bound(data_.begin(), data_.end(), key, std::cref(comp_));
  }

  template <typename Q>
  [[nodiscard]] const_iterator upper(const Q& key) const {
    return std::upper_bound(data_.begin(), data_.end(), key, std::cref(comp_));
  }

  template <typename Q>
  [[nodiscard]] const_iterator find_key(const Q& key) const {
    const auto pos = lower(key);
    return pos != end() && !comp_(key, *pos) ? pos : end();
  }

  template <typename Q>
  size_type erase_key(const Q& key) {
    const auto first = lower(key);
    const auto last = upper(key);
    const auto count = static_cast<size_type>(std::distance(first, last));
    erase(first, last);
    return count;
  }

  // Everything that can fail for lack of memory happens before the first change. The key may be one of this set, so
  // the new one is built first.
  template <typename K>
  std::pair<iterator, bool> insert_unique(K&& key) {
    const auto pos = lower(key);
    if (pos != end() && !comp_(key, *pos)) {
      return {pos, false};
    }
    const difference_type offset = std::distance(cbegin(), pos);
    Key added(std::forward<K>(key));
    if (data_.size() == data_.capacity()) {
      constexpr size_type first_capacity = 4;
      data_.reserve(std::max(first_capacity, data_.size() * 2));
    }
    clear_on_error([this, offset, &added] { data_.insert(std::next(data_.begin(), offset), std::move(added)); });
    return {std::next(cbegin(), offset), true};
  }
};

}  // namespace trysac::flat_containers
