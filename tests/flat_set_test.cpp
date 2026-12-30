#include <catch2/catch_test_macros.hpp>
#include <concepts>
#include <cstddef>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "test_helpers.hpp"
#include "trysac/flat_containers/flat_set.hpp"

using flat_containers_test::counting_allocator;
using trysac::flat_containers::flat_set;

TEST_CASE("flat_set insert/find/erase", "[flat_set]") {
  flat_set<int> s;
  auto [it, inserted] = s.insert(3);
  CHECK(inserted);
  CHECK(*it == 3);
  auto [it2, inserted2] = s.insert(3);
  CHECK_FALSE(inserted2);
  CHECK(*it2 == 3);
  s.insert(1);
  s.insert(2);
  CHECK(s.size() == 3);
  const auto two = s.find(2);
  REQUIRE(two != s.end());
  CHECK(*two == 2);
  const auto missing = s.find(5);
  CHECK(missing == s.end());
  s.erase(2);
  CHECK_FALSE(s.contains(2));
}

TEST_CASE("flat_set transparent lookup", "[flat_set]") {
  flat_set<std::string, std::less<>> s;
  s.insert(std::string("apple"));
  s.insert(std::string("banana"));
  const std::string_view sv = "banana";
  const auto it = s.find(sv);
  CHECK(it != s.end());
  CHECK(*it == "banana");
  CHECK_FALSE(s.contains("apricot"));
}

TEST_CASE("flat_set iterators are random access", "[flat_set]") {
  using set_type = flat_set<int>;
  static_assert(std::random_access_iterator<set_type::iterator>);
  static_assert(std::random_access_iterator<set_type::const_iterator>);
}

TEST_CASE("flat_set elements are read only", "[flat_set]") {
  using set_type = flat_set<int>;
  static_assert(std::same_as<std::iter_reference_t<set_type::iterator>, const int&>);
  static_assert(std::same_as<set_type::iterator, set_type::const_iterator>);
  const set_type s{2, 1, 2};
  CHECK(s.size() == 2);
}

TEST_CASE("flat_set range insert merges and drops duplicates", "[flat_set]") {
  flat_set<int> s{5, 1};
  const std::vector<int> input{4, 5, 2, 4, 1};
  s.insert(input.begin(), input.end());
  CHECK(std::vector<int>(s.begin(), s.end()) == std::vector<int>{1, 2, 4, 5});
}

TEST_CASE("flat_set transparent erase and contains", "[flat_set]") {
  flat_set<std::string, std::less<>> s{"apple", "banana"};
  CHECK(s.contains(std::string_view("apple")));
  CHECK(s.erase(std::string_view("apple")) == 1);
  CHECK(s.erase(std::string_view("apple")) == 0);
  CHECK_FALSE(s.contains(std::string_view("apple")));
}

TEST_CASE("flat_set uses the given allocator", "[flat_set]") {
  std::size_t allocs = 0;
  std::size_t deallocs = 0;
  {
    flat_set<int, std::less<>, counting_allocator<int>> s(std::less<>{}, counting_allocator<int>(allocs, deallocs));
    s.insert(1);
    CHECK(allocs == 1);
  }
  CHECK(allocs == deallocs);
}
