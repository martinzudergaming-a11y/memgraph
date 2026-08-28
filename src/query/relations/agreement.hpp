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
/// Where equality and equivalence give the same answer.
///
/// The relations openCypher defines over values agree everywhere except over
/// two of them. A Null is one: equality answers Null about it and decides
/// nothing, where equivalence holds two Nulls alike. A NaN is the other:
/// equality reads it as different from itself, where the order places every NaN
/// together and equivalence follows the order. A structure built on one relation
/// and asked a question belonging to another is sound exactly where they agree,
/// which is what this answers.
#pragma once

#include <algorithm>
#include <cmath>
#include <variant>

#include "query/typed_value.hpp"
#include "storage/v2/property_value.hpp"

namespace memgraph::query::relations {

namespace detail {

/// Whether a value carries a NaN anywhere, itself included.
///
/// A point is walked too: it holds its coordinates as doubles, any of which can
/// be one.
inline bool ContainsNaN(TypedValue const &value) {
  switch (value.type()) {
    using enum TypedValue::Type;
    case Double:
      return std::isnan(value.ValueDouble());
    case List:
      return std::ranges::any_of(value.ValueList(), [](auto const &element) { return ContainsNaN(element); });
    case Map:
      return std::ranges::any_of(value.ValueMap(), [](auto const &kv) { return ContainsNaN(kv.second); });
    case Point2d: {
      auto const point = value.ValuePoint2d();
      return std::isnan(point.x()) || std::isnan(point.y());
    }
    case Point3d: {
      auto const point = value.ValuePoint3d();
      return std::isnan(point.x()) || std::isnan(point.y()) || std::isnan(point.z());
    }
    case Null:
    case Bool:
    case Int:
    case String:
    case Vertex:
    case Edge:
    case Path:
    case Date:
    case LocalTime:
    case LocalDateTime:
    case ZonedDateTime:
    case Duration:
    case Graph:
    case VirtualGraph:
    case Function:
    case Enum:
    case VirtualEdge:
    case VirtualNode:
      return false;
  }
  return false;
}

/// The same question over a stored value.
inline bool ContainsNaN(storage::PropertyValue const &value) {
  switch (value.type()) {
    using enum storage::PropertyValueType;
    case Double:
      return std::isnan(value.ValueDouble());
    case List:
      return std::ranges::any_of(value.ValueList(), [](auto const &element) { return ContainsNaN(element); });
    case Map:
      return std::ranges::any_of(value.ValueMap(), [](auto const &kv) { return ContainsNaN(kv.second); });
    case DoubleList:
      return std::ranges::any_of(value.ValueDoubleList(), [](double element) { return std::isnan(element); });
    case NumericList:
      return std::ranges::any_of(value.ValueNumericList(), [](auto const &element) {
        return std::holds_alternative<double>(element) && std::isnan(std::get<double>(element));
      });
    case Point2d: {
      auto const point = value.ValuePoint2d();
      return std::isnan(point.x()) || std::isnan(point.y());
    }
    case Point3d: {
      auto const point = value.ValuePoint3d();
      return std::isnan(point.x()) || std::isnan(point.y()) || std::isnan(point.z());
    }
    // An integer list holds no double, so none of its elements can be one.
    case IntList:
    case Null:
    case Bool:
    case Int:
    case String:
    case TemporalData:
    case ZonedTemporalData:
    case Enum:
    case VectorIndexId:
      return false;
  }
  return false;
}

/// Whether a stored value carries a Null anywhere, itself included.
inline bool ContainsNull(storage::PropertyValue const &value) {
  switch (value.type()) {
    using enum storage::PropertyValueType;
    case Null:
      return true;
    case List:
      return std::ranges::any_of(value.ValueList(), [](auto const &element) { return ContainsNull(element); });
    case Map:
      return std::ranges::any_of(value.ValueMap(), [](auto const &kv) { return ContainsNull(kv.second); });
    // The numeric lists hold their elements unboxed, so none of them can be a Null.
    case IntList:
    case DoubleList:
    case NumericList:
    case Bool:
    case Int:
    case Double:
    case String:
    case TemporalData:
    case ZonedTemporalData:
    case Enum:
    case Point2d:
    case Point3d:
    case VectorIndexId:
      return false;
  }
}

}  // namespace detail

/// Whether a structure matching by equivalence may answer an equality question
/// about this value.
///
/// The two relations agree everywhere except over a Null: equivalence holds two
/// Nulls alike, while equality answers Null and decides nothing. A value
/// carrying a Null anywhere, itself included, is therefore one whose equality
/// answer such a structure cannot give, and the caller has to ask equality
/// directly instead.
///
/// The lookup structures in the engine are keyed by equivalence because that is
/// what a hash table can do. This is the condition under which they are
/// entitled to answer.
inline bool EqualityAgreesWithEquivalence(TypedValue const &value) {
  return !ContainsNull(value) && !detail::ContainsNaN(value);
}

/// The same condition over a stored value.
///
/// An index orders and keys its entries by equivalence, so a lookup may stand in
/// for a Filter only where the two relations agree. The value being sought is the
/// one that has to satisfy this: carrying no Null, every entry the index returns
/// is equal and every entry it passes over is not, so the lookup is exact;
/// carrying one, equality decides nothing for any entry at all and the index has
/// no answer to give.
inline bool EqualityAgreesWithEquivalence(storage::PropertyValue const &value) {
  return !detail::ContainsNull(value) && !detail::ContainsNaN(value);
}

}  // namespace memgraph::query::relations
