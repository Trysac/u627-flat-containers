#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "test_helpers.hpp"
#include "trysac/flat_containers/flat_map.hpp"

using flat_containers_test::counting_allocator;
using trysac::flat_containers::flat_map;
using trysac::flat_containers::sorted_unique;

namespace {
int& flat_map_subscript(flat_map<int, int>& m, const int& key) {
  using map_type = flat_map<int, int>;
  const auto fn = static_cast<int& (map_type::*)(const int&)>(&map_type::operator[]);
  return std::invoke(fn, m, key);
}
}  // namespace

TEST_CASE("flat_map insert/find/erase", "[flat_map]") {
  flat_map<int, std::string> m;
  auto [it1, inserted1] = m.insert({1, std::string("one")});
  CHECK(inserted1);
  CHECK(it1->first() == 1);
  CHECK(it1->second() == "one");

  auto [it2, inserted2] = m.insert({1, std::string("uno")});
  CHECK_FALSE(inserted2);
  CHECK(it2->second() == "one");

  m.insert({3, std::string("three")});
  m.insert({2, std::string("two")});
  CHECK(m.size() == 3);
  CHECK(m.find(2)->second() == "two");
  const auto missing = m.find(5);
  CHECK(missing == m.end());

  m.erase(2);
  CHECK_FALSE(m.contains(2));
  CHECK(m.size() == 2);
}

TEST_CASE("flat_map sorted_unique constructor validates", "[flat_map]") {
  SECTION("valid data") {
    std::vector<int> keys{1, 2, 3};
    std::vector<std::string> values{std::string("a"), std::string("b"), std::string("c")};
    const bool checked = true;
    const flat_map<int, std::string> m(sorted_unique, std::move(keys), std::move(values), checked);
    CHECK(m.size() == 3);
    CHECK(m.find(2)->second() == "b");
  }
  SECTION("invalid data throws") {
    std::vector<int> keys{1, 1};
    std::vector<std::string> values{std::string("a"), std::string("b")};
    CHECK_THROWS_MATCHES((flat_map<int, std::string>(sorted_unique, std::move(keys), std::move(values), true)),
                         std::invalid_argument,
                         Catch::Matchers::Message("flat_map(sorted_unique): keys not strictly increasing"));
  }
  SECTION("size mismatch throws") {
    std::vector<int> keys{1};
    std::vector<std::string> values;
    CHECK_THROWS_MATCHES((flat_map<int, std::string>(sorted_unique, std::move(keys), std::move(values), true)),
                         std::invalid_argument,
                         Catch::Matchers::Message("flat_map(sorted_unique): keys and values sizes differ"));
  }
}

TEST_CASE("flat_map transparent lookup", "[flat_map]") {
  flat_map<std::string, int, std::less<>> m;
  m.insert({std::string("apple"), 1});
  m.insert({std::string("banana"), 2});
  CHECK(m.contains("apple"));
  CHECK_FALSE(m.contains("apricot"));
  const std::string_view sv = "banana";
  const auto it = m.find(sv);  // no string allocation
  CHECK(it != m.end());
  CHECK(it->first() == "banana");
}

TEST_CASE("flat_map operator[]", "[flat_map]") {
  flat_map<int, int> m;
  flat_map_subscript(m, 1) = 100;
  flat_map_subscript(m, 2) = 200;
  CHECK(flat_map_subscript(m, 1) == 100);
  CHECK(flat_map_subscript(m, 2) == 200);
  CHECK(m.size() == 2);
  flat_map_subscript(m, 1) = 101;
  CHECK(flat_map_subscript(m, 1) == 101);
  CHECK(m.size() == 2);
}

TEST_CASE("flat_map insert_or_assign", "[flat_map]") {
  flat_map<int, std::string> m;
  m.insert_or_assign(1, std::string("one"));
  CHECK(m.at(1) == "one");
  m.insert_or_assign(1, std::string("uno"));
  CHECK(m.at(1) == "uno");
  CHECK(m.size() == 1);
}

TEST_CASE("flat_map try_emplace and lower_bound", "[flat_map]") {
  flat_map<int, std::string> m;
  auto [it1, inserted1] = m.try_emplace(10, std::string("ten"));
  CHECK(inserted1);
  CHECK(it1->second() == "ten");
  auto [it2, inserted2] = m.try_emplace(10, std::string("ignored"));
  CHECK_FALSE(inserted2);
  CHECK(it2->second() == "ten");
  m.try_emplace(20, 3, 'x');
  CHECK(m.at(20) == "xxx");
  const auto lower = m.lower_bound(15);
  REQUIRE(lower != m.end());
  CHECK(lower->first() == 20);
  CHECK(m.lower_bound(10)->first() == 10);
  CHECK(m.lower_bound(21) == m.end());
}

TEST_CASE("flat_map<K, V> value_comp orders by key", "[flat_map]") {
  flat_map<int, std::string> m;
  m.insert({1, std::string("one")});
  m.insert({2, std::string("two")});
  const auto comp = m.value_comp();
  CHECK(comp({1, std::string("one")}, {2, std::string("two")}));
  CHECK_FALSE(comp({2, std::string("two")}, {1, std::string("one")}));
}

TEST_CASE("flat_map iterators are random access", "[flat_map]") {
  using map_type = flat_map<int, int>;
  static_assert(std::random_access_iterator<map_type::iterator>);
  static_assert(std::random_access_iterator<map_type::const_iterator>);
  map_type m;
  m.insert({1, 10});
  m.insert({2, 20});
  auto it = m.begin();
  CHECK((*it).first() == 1);
  CHECK(it->second() == 10);
  ++it;
  CHECK((*it).first() == 2);
  it--;
  CHECK((*it).second() == 10);
  it += 2;
  CHECK(it == m.end());
}

namespace {
struct counting_less {
  inline static std::size_t comparisons = 0;
  bool operator()(int a, int b) const {
    ++comparisons;
    return a < b;
  }
};
}  // namespace

// Bulk insert sorts once: n log n comparisons, not n squared.
TEST_CASE("bulk_insert_is_linearithmic", "[flat_map]") {
  constexpr int n = 2000;
  std::vector<std::pair<int, int>> input;
  input.reserve(n);
  for (int i = 0; i < n; ++i) {
    const auto key = static_cast<int>((static_cast<long long>(i) * 7919) % n);
    input.emplace_back(key, key * 2);
  }
  counting_less::comparisons = 0;
  flat_map<int, int, counting_less> m;
  m.insert(input.begin(), input.end());
  const std::size_t limit = 150000;  // quadratic insertion would need about 2,000,000
  CHECK(counting_less::comparisons < limit);
  REQUIRE(m.size() == static_cast<std::size_t>(n));
  for (int i = 0; i < n; ++i) {
    const auto found = m.find(i);
    REQUIRE(found != m.end());
    CHECK(found->second() == i * 2);
  }
}

TEST_CASE("flat_map range insert keeps existing values on duplicate keys", "[flat_map]") {
  flat_map<int, int> m;
  m.insert({2, 20});
  const std::vector<std::pair<int, int>> input{{2, 99}, {1, 10}, {3, 30}, {3, 88}};
  m.insert(input.begin(), input.end());
  REQUIRE(m.size() == 3);
  CHECK(m.at(1) == 10);
  CHECK(m.at(2) == 20);
  CHECK(m.at(3) == 30);
}

TEST_CASE("flat_map keys are read only", "[flat_map]") {
  using map_type = flat_map<int, int>;
  using reference = std::iter_reference_t<map_type::iterator>;
  using const_reference = std::iter_reference_t<map_type::const_iterator>;
  static_assert(std::same_as<decltype(std::declval<reference>().first()), const int&>);
  static_assert(std::same_as<decltype(std::declval<reference>().second()), int&>);
  static_assert(std::same_as<decltype(std::declval<const_reference>().second()), const int&>);
  static_assert(std::convertible_to<map_type::iterator, map_type::const_iterator>);
  static_assert(!std::convertible_to<map_type::const_iterator, map_type::iterator>);
  map_type m{{1, 10}};
  m.begin()->second() = 11;
  CHECK(m.at(1) == 11);
}

TEST_CASE("flat_map transparent erase and contains", "[flat_map]") {
  flat_map<std::string, int, std::less<>> m{{"apple", 1}, {"banana", 2}};
  CHECK(m.contains(std::string_view("apple")));
  CHECK(m.erase(std::string_view("apple")) == 1);
  CHECK(m.erase(std::string_view("apple")) == 0);
  CHECK_FALSE(m.contains(std::string_view("apple")));
}

TEST_CASE("flat_map uses the given allocator", "[flat_map]") {
  using alloc = counting_allocator<std::pair<int, int>>;
  std::size_t allocs = 0;
  std::size_t deallocs = 0;
  {
    flat_map<int, int, std::less<>, alloc> m(std::less<>{}, alloc(allocs, deallocs));
    m.try_emplace(1, 10);
    CHECK(allocs == 2);  // one array of keys, one of values
  }
  CHECK(allocs == deallocs);
}

namespace {
struct throwing_value {
  int value;
  explicit throwing_value(int v) : value(v) {
    if (v < 0) {
      throw std::runtime_error("negative value");
    }
  }
};
}  // namespace

TEST_CASE("flat_map keeps keys and values paired when a value cannot be built", "[flat_map]") {
  flat_map<int, throwing_value> m;
  m.try_emplace(1, 10);
  m.try_emplace(3, 30);
  CHECK_THROWS_AS(m.try_emplace(2, -1), std::runtime_error);
  CHECK(m.size() == 2);
  for (const auto& entry : m) {
    CHECK(entry.second().value == entry.first() * 10);
  }
}

TEST_CASE("flat_map README example", "[flat_map]") {
  flat_map<std::string, int, std::less<>> stock{{"pear", 4}, {"apple", 7}};
  stock.insert_or_assign("fig", 2);
  const std::string_view wanted = "apple";
  const auto found = stock.find(wanted);
  REQUIRE(found != stock.end());
  CHECK(found->second() == 7);
  std::string names;
  for (const auto& entry : stock) {
    names += entry.first() + " ";
  }
  CHECK(names == "apple fig pear ");
}

namespace {
template <typename Map>
long long time_lookups(const Map& map, int count) {
  const auto start = std::chrono::steady_clock::now();
  int found = 0;
  for (int i = 0; i < count; ++i) {
    found += map.find(i) == map.end() ? 0 : 1;
  }
  const auto elapsed = std::chrono::steady_clock::now() - start;
  CHECK(found == count);
  return std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
}
}  // namespace

// Prints its numbers and asserts no time. Hidden: run it with `unit_tests "[.benchmark]"`.
TEST_CASE("lookup timing against std::map", "[.benchmark]") {
  constexpr int n = 100'000;
  std::vector<std::pair<int, int>> input;
  input.reserve(n);
  for (int i = 0; i < n; ++i) {
    input.emplace_back(i, i);
  }
  const flat_map<int, int> flat(input.begin(), input.end());
  const std::map<int, int> tree(input.begin(), input.end());
  std::cout << n << " lookups: flat_map " << time_lookups(flat, n) << " us, std::map " << time_lookups(tree, n)
            << " us\n";
}
