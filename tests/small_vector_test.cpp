#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <cstddef>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "test_helpers.hpp"
#include "trysac/flat_containers/small_vector.hpp"

using flat_containers_test::counting_allocator;
using flat_containers_test::pinned_allocator;
using flat_containers_test::ThrowOnNthCopy;
using trysac::flat_containers::small_vector;

namespace {
template <typename Vec>
Vec move_out(Vec& value) {
  return std::move(value);
}
}  // namespace

TEST_CASE("small_vector<T, N> inline storage does not allocate up to N", "[small_vector]") {
  std::size_t allocs = 0;
  std::size_t deallocs = 0;
  {
    small_vector<int, 5, counting_allocator<int>> v{counting_allocator<int>(allocs, deallocs)};
    CHECK(v.is_inline());
    for (int i = 0; i < 5; ++i) {
      v.push_back(i);
      CHECK(v.is_inline());
    }
    CHECK(allocs == 0);
    CHECK(deallocs == 0);
    CHECK(v.size() == 5);
  }
  CHECK(allocs == 0);
  CHECK(deallocs == 0);

  // grow beyond N triggers allocation
  {
    small_vector<int, 5, counting_allocator<int>> v{counting_allocator<int>(allocs, deallocs)};
    for (int i = 0; i < 6; ++i) {
      v.push_back(i);
    }
    CHECK_FALSE(v.is_inline());
    CHECK(allocs > 0);
    CHECK(deallocs == 0);  // deallocation happens at destruction
  }
  CHECK(allocs > 0);
  CHECK(deallocs > 0);
}

TEST_CASE("small_vector move semantics", "[small_vector]") {
  SECTION("inline move moves elements") {
    small_vector<std::string, 3> a{"a", "b", "c"};
    CHECK(a.is_inline());
    const auto b = move_out(a);
    CHECK(b.is_inline());
    CHECK(b.size() == 3);
    CHECK(b.at(0) == "a");
    CHECK(b.at(2) == "c");
    CHECK(a.empty());
    CHECK(a.is_inline());  // moved-from is still inline, empty
  }
  SECTION("heap move takes buffer") {
    small_vector<std::string, 2> a{"a", "b", "c", "d"};
    CHECK_FALSE(a.is_inline());
    auto* const old_data = a.data();
    const auto b = move_out(a);
    CHECK_FALSE(b.is_inline());
    CHECK(b.data() == old_data);  // buffer transferred
    CHECK(a.empty());
    CHECK(a.is_inline());
  }
}

// small_vector<T, N> keeps up to N elements inline.
TEST_CASE("push_back of an own element survives growth", "[small_vector]") {
  small_vector<int, 4> v{1, 2, 3, 4};
  v.push_back(v.at(0));  // grows while referencing own element
  CHECK(v.size() == 5);
  CHECK(v.at(0) == 1);
  CHECK(v.at(4) == 1);  // value copied from old v[0]
}

TEST_CASE("small_vector strong guarantee on copy throw during growth", "[small_vector]") {
  ThrowOnNthCopy::copy_count = 0;
  ThrowOnNthCopy::throw_on = 2;  // throws while copying the second old element during growth
  small_vector<ThrowOnNthCopy, 2> v;
  v.emplace_back(1);
  v.emplace_back(2);
  CHECK(v.is_inline());
  CHECK_THROWS_AS(v.emplace_back(3), std::runtime_error);
  // vector retains original values
  REQUIRE(v.size() == 2);
  CHECK(v.at(0).value == 1);
  CHECK(v.at(1).value == 2);
  CHECK(v.is_inline());
  ThrowOnNthCopy::throw_on = -1;
}

TEST_CASE("small_vector iterators are random access", "[small_vector]") {
  using vec = small_vector<int, 4>;
  static_assert(std::random_access_iterator<vec::iterator>);
  static_assert(std::random_access_iterator<vec::const_iterator>);
  vec v{3, 1, 2};
  std::ranges::sort(v);
  CHECK(v == vec{1, 2, 3});
}

TEST_CASE("small_vector standard operations", "[small_vector]") {
  small_vector<int, 3> v;
  CHECK(v.empty());
  v.insert(v.begin(), 10);
  v.insert(v.end(), 20);
  v.insert(std::next(v.begin(), 1), 15);
  CHECK(v.size() == 3);
  CHECK(v.at(0) == 10);
  CHECK(v.at(1) == 15);
  CHECK(v.at(2) == 20);

  v.erase(std::next(v.begin(), 1));
  CHECK(v.size() == 2);
  CHECK(v.at(1) == 20);

  v.resize(5, 99);
  CHECK(v.size() == 5);
  CHECK(v.at(4) == 99);
  v.resize(1);
  CHECK(v.size() == 1);
  CHECK(v.at(0) == 10);

  v.clear();
  CHECK(v.empty());
}

TEST_CASE("small_vector insert, assign and resize accept an own element", "[small_vector]") {
  using vec = small_vector<std::string, 2>;
  vec v{"first value, too long for a short string", "b", "c"};
  const vec original = v;
  v.insert(v.begin(), v.at(2));
  CHECK(v == vec{"c", original.at(0), "b", "c"});
  v.insert(std::next(v.begin(), 1), 3, v.at(1));
  CHECK(v == vec{"c", original.at(0), original.at(0), original.at(0), original.at(0), "b", "c"});
  v.resize(9, v.at(1));
  CHECK(v.at(8) == original.at(0));
  v.assign(4, v.at(8));
  CHECK(v == vec{original.at(0), original.at(0), original.at(0), original.at(0)});
}

TEST_CASE("small_vector accepts single-pass iterators", "[small_vector]") {
  using vec = small_vector<int, 2>;
  using input = std::istream_iterator<int>;
  std::istringstream first("1 2 3 4 5");
  vec v(input(first), input{});
  CHECK(v == vec{1, 2, 3, 4, 5});
  std::istringstream second("7 8 9");
  v.insert(std::next(v.begin(), 1), input(second), input{});
  CHECK(v == vec{1, 7, 8, 9, 2, 3, 4, 5});
  std::istringstream third("6 6 6");
  v.assign(input(third), input{});
  CHECK(v == vec{6, 6, 6});
}

TEST_CASE("small_vector holds move-only elements", "[small_vector]") {
  small_vector<std::unique_ptr<int>, 2> v;
  for (int i = 0; i < 5; ++i) {
    v.push_back(std::make_unique<int>(i));
  }
  v.insert(v.begin(), std::make_unique<int>(9));
  v.erase(std::next(v.begin(), 1));
  const auto moved = move_out(v);
  CHECK(v.empty());
  REQUIRE(moved.size() == 5);
  CHECK(*moved.at(0) == 9);
  CHECK(*moved.at(1) == 1);
  CHECK(*moved.at(4) == 4);
}

TEST_CASE("small_vector swaps inline and heap storage", "[small_vector]") {
  using vec = small_vector<std::string, 2>;
  vec small{"a"};
  vec large{"b", "c", "d"};
  small.swap(large);
  CHECK(small == vec{"b", "c", "d"});
  CHECK(large == vec{"a"});
  CHECK(large.is_inline());
  CHECK_FALSE(small.is_inline());
}

TEST_CASE("small_vector never frees a block through another allocator", "[small_vector]") {
  std::map<const void*, int> owners;
  int mistakes = 0;
  {
    using alloc = pinned_allocator<std::string>;
    using vec = small_vector<std::string, 2, alloc>;
    vec source({"a", "b", "c"}, alloc(1, owners, mistakes));
    vec target({"x", "y", "z", "w"}, alloc(2, owners, mistakes));
    target = move_out(source);
    CHECK(target.get_allocator().id == 2);
    REQUIRE(target.size() == 3);
    CHECK(target.at(2) == "c");
    vec copy(alloc(3, owners, mistakes));
    copy = target;
    CHECK(copy.get_allocator().id == 3);
    CHECK(copy.size() == 3);
  }
  CHECK(mistakes == 0);
  CHECK(owners.empty());
}

TEST_CASE("small_vector reports a length it cannot hold", "[small_vector]") {
  small_vector<int, 2> v{1};
  CHECK_THROWS_AS(v.reserve(v.max_size() + 1), std::length_error);
  CHECK_THROWS_AS(v.at(1), std::out_of_range);
  CHECK(v.at(0) == 1);
}
