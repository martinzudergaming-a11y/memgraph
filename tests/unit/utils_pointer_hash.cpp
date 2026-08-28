// Copyright 2026 Memgraph Ltd.
//
// Use of this software is governed by the Business Source License
// included in the file licenses/BSL.txt; by using this file, you agree to be bound by the terms of the Business Source
// License, and you may not use this file except in compliance with the Business Source License.
//
// As of the Change Date specified in that file, in accordance with
// the Business Source License, use of this software will be governed
// by the Apache License, Version 2.0, included in the file
// licenses/APL.txt.

#include <cstdint>
#include <unordered_set>
#include <vector>

#include <gtest/gtest.h>

#include "utils/pointer_hash.hpp"

using memgraph::utils::PointerHash;

namespace {

struct Aligned {
  alignas(64) char storage[64];
};

/// Addresses as an allocator hands them out: a run of equally spaced values.
std::vector<std::uintptr_t> SpacedAddresses(std::uintptr_t base, std::uintptr_t stride, size_t count) {
  std::vector<std::uintptr_t> addresses;
  addresses.reserve(count);
  for (size_t i = 0; i < count; ++i) {
    addresses.push_back(base + i * stride);
  }
  return addresses;
}

size_t DistinctLowBits(std::vector<std::uintptr_t> const &addresses, unsigned bits) {
  auto const mask = (size_t{1} << bits) - 1;
  std::unordered_set<size_t> buckets;
  for (auto address : addresses) {
    buckets.insert(PointerHash{}(reinterpret_cast<Aligned const *>(address)) & mask);
  }
  return buckets.size();
}

}  // namespace

TEST(PointerHash, IsStableForOneAddress) {
  Aligned object{};
  EXPECT_EQ(PointerHash{}(&object), PointerHash{}(&object));
}

TEST(PointerHash, SeparatesDistinctAddresses) {
  std::vector<Aligned> objects(64);
  std::unordered_set<size_t> hashes;
  for (auto const &object : objects) {
    hashes.insert(PointerHash{}(&object));
  }
  EXPECT_EQ(hashes.size(), objects.size());
}

// An open-addressed table indexes on the low bits of the hash, and allocation
// alignment holds the low bits of an address constant. A hash that passes the
// address through would leave those slots empty and pile every key onto the
// rest, so what is asserted is the spread over the low bits, not merely that
// distinct addresses hash differently.
TEST(PointerHash, SpreadsAlignedAddressesOverLowBits) {
  // 1024 addresses 64 bytes apart: the low six bits never vary.
  auto const addresses = SpacedAddresses(0x7f0000000000, 64, 1024);

  auto const distinct = DistinctLowBits(addresses, 10);

  // 1024 keys thrown at 1024 buckets fill about 1 - 1/e of them when the hash is
  // uniform. Passing the address through would reach 16, one per distinct value
  // of the bits above the alignment.
  EXPECT_GT(distinct, 550) << "low bits of the hash do not spread aligned addresses";
}

TEST(PointerHash, SpreadsPageSpacedAddressesOverLowBits) {
  // Allocations a page apart hold twelve low bits constant, which is worse.
  auto const addresses = SpacedAddresses(0x7f0000000000, 4096, 1024);

  auto const distinct = DistinctLowBits(addresses, 10);

  EXPECT_GT(distinct, 550) << "low bits of the hash do not spread page-spaced addresses";
}

TEST(PointerHash, HashesNullptr) { EXPECT_NO_THROW((void)PointerHash{}(static_cast<Aligned const *>(nullptr))); }
