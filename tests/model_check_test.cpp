#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <vector>

#include "trysac/flat_containers/flat_map.hpp"
#include "trysac/flat_containers/flat_set.hpp"
#include "trysac/flat_containers/small_vector.hpp"

using trysac::flat_containers::flat_map;
using trysac::flat_containers::flat_set;
using trysac::flat_containers::small_vector;

namespace {

int& flat_map_subscript(flat_map<int, int>& m, const int& key) {
  using map_type = flat_map<int, int>;
  const auto fn = static_cast<int& (map_type::*)(const int&)>(&map_type::operator[]);
  return std::invoke(fn, m, key);
}

// Model check small_vector against std::vector with 100,000 random operations.
void model_check_small_vector(std::uint64_t seed) {
  std::mt19937_64 rng(seed);
  small_vector<int, 8> actual;
  std::vector<int> model;
  for (int step = 0; step < 100'000; ++step) {
    const auto op = static_cast<int>(rng() % 4);
    if (op == 0 || actual.empty()) {
      const auto val = static_cast<int>(rng() % 1000);
      actual.push_back(val);
      model.push_back(val);
    } else if (op == 1) {
      actual.pop_back();
      model.pop_back();
    } else if (op == 2) {
      const auto idx = static_cast<int>(rng() % (model.size() + 1));
      const auto val = static_cast<int>(rng() % 1000);
      actual.insert(std::next(actual.begin(), idx), val);
      model.insert(model.begin() + idx, val);
    } else {
      const auto idx = static_cast<int>(rng() % model.size());
      actual.erase(std::next(actual.begin(), idx));
      model.erase(model.begin() + idx);
    }
    if (!std::ranges::equal(actual, model)) {
      FAIL("small_vector differs from std::vector after step " << step);
    }
  }
}

// Whether a flat_map has the same keys and values, in the same order, as a std::map.
bool same_elements(const flat_map<int, int>& actual, const std::map<int, int>& model) {
  auto mine = actual.begin();
  for (const auto& [key, value] : model) {
    if (mine == actual.end() || mine->first() != key || mine->second() != value) {
      return false;
    }
    ++mine;
  }
  return mine == actual.end();
}

// Model check flat_map against std::map.
void model_check_flat_map(std::uint64_t seed) {
  std::mt19937_64 rng(seed);
  flat_map<int, int> actual;
  std::map<int, int> model;
  for (int step = 0; step < 100'000; ++step) {
    const auto key = static_cast<int>(rng() % 200);
    const auto val = static_cast<int>(rng() % 1000);
    switch (rng() % 5) {
      case 0:
        actual.insert({key, val});
        model.insert({key, val});
        break;
      case 1:
        actual.erase(key);
        model.erase(key);
        break;
      case 2: {
        const auto ita = actual.find(key);
        const auto itm = model.find(key);
        REQUIRE((ita == actual.end()) == (itm == model.end()));
        if (ita != actual.end()) {
          REQUIRE(ita->second() == itm->second);
        }
        break;
      }
      case 3:
        flat_map_subscript(actual, key) = val;
        model[key] = val;
        break;
      default:
        actual.insert_or_assign(key, val);
        model[key] = val;
        break;
    }
    if (!same_elements(actual, model)) {
      FAIL("flat_map differs from std::map after step " << step);
    }
  }
}

// Model check flat_set against std::set.
void model_check_flat_set(std::uint64_t seed) {
  std::mt19937_64 rng(seed);
  flat_set<int> actual;
  std::set<int> model;
  for (int step = 0; step < 100'000; ++step) {
    const auto val = static_cast<int>(rng() % 200);
    switch (rng() % 4) {
      case 0:
        actual.insert(val);
        model.insert(val);
        break;
      case 1:
        actual.erase(val);
        model.erase(val);
        break;
      case 2: {
        const auto ita = actual.find(val);
        const auto itm = model.find(val);
        REQUIRE((ita == actual.end()) == (itm == model.end()));
        if (ita != actual.end()) {
          REQUIRE(*ita == *itm);
        }
        break;
      }
      default:
        if (actual.contains(val) != model.contains(val)) {
          FAIL("contains differs after step " << step);
        }
        break;
    }
    if (!std::ranges::equal(actual, model)) {
      FAIL("flat_set differs from std::set after step " << step);
    }
  }
}

}  // namespace

TEST_CASE("model_check small_vector vs std::vector", "[model_check]") { model_check_small_vector(20260101); }

TEST_CASE("model_check flat_map vs std::map", "[model_check]") { model_check_flat_map(20260101); }

TEST_CASE("model_check flat_set vs std::set", "[model_check]") { model_check_flat_set(20260101); }
