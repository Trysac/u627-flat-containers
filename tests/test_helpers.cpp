#include "test_helpers.hpp"

#include <cstddef>
#include <map>
#include <new>

namespace flat_containers_test {

void* take_block(std::size_t bytes, int id, std::map<const void*, int>& owners) {
  void* const block = ::operator new(bytes);
  owners.insert_or_assign(block, id);
  return block;
}

void free_block(void* block, int id, std::map<const void*, int>& owners, int& mistakes) noexcept {
  const auto owner = owners.find(block);
  if (owner == owners.end() || owner->second != id) {
    ++mistakes;
  } else {
    owners.erase(owner);
  }
  ::operator delete(block);
}

}  // namespace flat_containers_test
