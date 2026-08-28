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

#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace memgraph::utils {

/// Hashes a pointer by its address, mixed so that every bit of the result
/// depends on the whole address.
///
/// An open-addressed table indexes on the low bits of the hash, and those are
/// the bits an address carries least: alignment holds the lowest ones constant,
/// and allocations that are a power of two apart hold more than that constant.
/// Handing such a table the address unchanged leaves most of its slots empty.
///
/// Declaring the result avalanching tells Boost.Unordered that its own mixing
/// step would be redundant.
struct PointerHash {
  using is_avalanching = std::true_type;

  template <typename T>
  std::size_t operator()(T const *pointer) const noexcept {
    // The splitmix64 finalizer.
    auto value = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(pointer));
    value ^= value >> 30U;
    value *= 0xbf58476d1ce4e5b9ULL;
    value ^= value >> 27U;
    value *= 0x94d049bb133111ebULL;
    value ^= value >> 31U;
    return static_cast<std::size_t>(value);
  }
};

}  // namespace memgraph::utils
