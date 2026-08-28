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

/// @file
/// Equivalence: one of the four relations openCypher defines over values, the
/// one DISTINCT and grouping read.
///
/// It differs from equality only over a Null, which it holds equivalent to a
/// Null where equality answers Null and decides nothing. A container is walked
/// element by element for the same reason: deriving the container cases from
/// equality would inherit the Null it propagates and read that as a difference.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "query/relations/equality.hpp"
#include "query/typed_value.hpp"

namespace memgraph::query::relations::equivalence {

/// The two a set or a map keyed by this relation is built with.
///
/// A structure names them where it is declared, which is the only place the
/// choice between the four relations is visible: reaching for the standard
/// equality instead would silently key it by a different one.
using Hasher = TypedValue::Hash;
using KeyEqual = TypedValue::BoolEqual;

/// Whether two values are equivalent.
inline bool Equivalent(const TypedValue &lhs, const TypedValue &rhs) {
  // Equivalence differs from equality only in holding Null equivalent to Null,
  // and containers hold that of their elements too. Deriving the container
  // cases from equality would instead inherit the Null it propagates and read
  // it as not equivalent, so they are walked here. Only a pair of the same type
  // can differ that way, which lets every other pair reach equality below
  // through a single comparison; this is the hot path, since it is the one a
  // hash set of query values takes on every probe.
  if (lhs.type() == rhs.type()) {
    switch (lhs.type()) {
      using enum TypedValue::Type;
      case Null:
        return true;
      // Answering directly rather than through equality, which would build and
      // destroy a whole query value to carry one bit back.
      case Bool:
        return lhs.UnsafeValueBool() == rhs.UnsafeValueBool();
      case Int:
        return lhs.UnsafeValueInt() == rhs.UnsafeValueInt();
      case Double: {
        auto const lhs_value = lhs.UnsafeValueDouble();
        auto const rhs_value = rhs.UnsafeValueDouble();
        // Equivalence holds two values alike exactly where the order places
        // them alike, and the order places every NaN together. IEEE equality
        // separates them, itself included, so they are held here. The test is
        // reached only once the values differ, which no pair of numbers does.
        return lhs_value == rhs_value || (std::isnan(lhs_value) && std::isnan(rhs_value));
      }
      case String:
        return lhs.UnsafeValueString() == rhs.UnsafeValueString();
      case List: {
        const auto &list_lhs = lhs.UnsafeValueList();
        const auto &list_rhs = rhs.UnsafeValueList();
        return list_lhs.size() == list_rhs.size() &&
               std::equal(
                   list_lhs.begin(), list_lhs.end(), list_rhs.begin(), [](const TypedValue &l, const TypedValue &r) {
                     return Equivalent(l, r);
                   });
      }
      case Map: {
        const auto &map_lhs = lhs.UnsafeValueMap();
        const auto &map_rhs = rhs.UnsafeValueMap();
        if (map_lhs.size() != map_rhs.size()) return false;
        return std::ranges::all_of(map_lhs, [&](const auto &kv) {
          auto const it = map_rhs.find(kv.first);
          return it != map_rhs.end() && Equivalent(kv.second, it->second);
        });
      }
      default:
        break;
    }
  } else if (lhs.IsNull() || rhs.IsNull()) {
    return false;
  }

  TypedValue equality_result = equality::Equal(lhs, rhs);
  DMG_ASSERT(equality_result.type() == TypedValue::Type::Bool || equality_result.type() == TypedValue::Type::Null,
             "Equality between two TypedValues must result in either Null or Bool");
  return equality_result.type() == TypedValue::Type::Bool && equality_result.ValueBool();
}

/// A hash agreeing with Equivalent: two equivalent values hash alike.
///
/// Declared beside the relation it has to agree with, since a change to one
/// that is not made to the other is silent until a lookup misses.
size_t Hash(const TypedValue &value);

}  // namespace memgraph::query::relations::equivalence

namespace memgraph::query {

// The presentation surface. Defined here rather than out of line in a source
// file so that a caller including this header reaches the relation without a
// call: these are a hash set's per-probe comparison and its hash, and an
// out-of-line definition costs every caller a call it cannot see.

inline bool TypedValue::BoolEqual::operator()(const TypedValue &left, const TypedValue &right) const {
  return relations::equivalence::Equivalent(left, right);
}

inline size_t TypedValue::Hash::operator()(const TypedValue &value) const {
  return relations::equivalence::Hash(value);
}

}  // namespace memgraph::query
