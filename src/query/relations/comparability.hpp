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
/// Comparability: one of the four relations openCypher defines over values, the
/// one `< <= > >=` each read.
///
/// It is partial. `unordered` means two values have no order between them, which
/// is what a NaN is, and all four comparisons answer false for such a pair.
/// Nothing at all is returned when the comparison cannot be made from what is
/// known, which a Null operand and a pair of unlike types both are, and all four
/// then answer Null.
#pragma once

#include <compare>
#include <optional>

#include "query/fmt.hpp"
#include "query/typed_value.hpp"

namespace memgraph::query::relations::comparability {

/**
 * Orders two values of one type by what they hold, for the types
 * comparability admits.
 *
 * Nothing is returned for a type it does not admit, which is every type that
 * carries no order of its own plus the three orderability alone places; see
 * ComparePayloadOrderOnly for those. Between them the two cover every type
 * exactly once, so a type gains its ordering in one place only.
 *
 * The two values must be of the same type.
 */
inline std::optional<std::partial_ordering> ComparePayload(const TypedValue &a, const TypedValue &b) {
  switch (a.type()) {
    using enum TypedValue::Type;
    case Bool:
      return a.UnsafeValueBool() <=> b.UnsafeValueBool();
    case Int:
      return a.UnsafeValueInt() <=> b.UnsafeValueInt();
    case Double:
      return a.UnsafeValueDouble() <=> b.UnsafeValueDouble();
    case String:
      return a.UnsafeValueString() <=> b.UnsafeValueString();
    case Date:
      return a.UnsafeValueDate() <=> b.UnsafeValueDate();
    case LocalTime:
      return a.UnsafeValueLocalTime() <=> b.UnsafeValueLocalTime();
    case LocalDateTime:
      return a.UnsafeValueLocalDateTime() <=> b.UnsafeValueLocalDateTime();
    case ZonedDateTime:
      return a.UnsafeValueZonedDateTime() <=> b.UnsafeValueZonedDateTime();
    case Duration:
      return a.UnsafeValueDuration() <=> b.UnsafeValueDuration();

    case Null:
    case Enum:
    case Point2d:
    case Point3d:
    case List:
    case Map:
    case Vertex:
    case Edge:
    case VirtualEdge:
    case VirtualNode:
    case Path:
    case Graph:
    case VirtualGraph:
    case Function:
      return std::nullopt;
  }
}

/**
 * Orders two values of one type by what they hold, for the types orderability
 * places and comparability does not: an enum and the two points.
 *
 * Nothing is returned for every other type, which either belongs to
 * ComparePayload or carries no order at all.
 *
 * The two values must be of the same type.
 */
inline std::optional<std::partial_ordering> ComparePayloadOrderOnly(const TypedValue &a, const TypedValue &b) {
  switch (a.type()) {
    using enum TypedValue::Type;
    case Enum:
      return a.UnsafeValueEnum() <=> b.UnsafeValueEnum();
    case Point2d:
      return a.UnsafeValuePoint2d() <=> b.UnsafeValuePoint2d();
    case Point3d:
      return a.UnsafeValuePoint3d() <=> b.UnsafeValuePoint3d();

    case Null:
    case Bool:
    case Int:
    case Double:
    case String:
    case Date:
    case LocalTime:
    case LocalDateTime:
    case ZonedDateTime:
    case Duration:
    case List:
    case Map:
    case Vertex:
    case Edge:
    case VirtualEdge:
    case VirtualNode:
    case Path:
    case Graph:
    case VirtualGraph:
    case Function:
      return std::nullopt;
  }
}

/**
 * Where one value falls relative to another under comparability, the relation
 * the four ordered comparisons below are each one reading of.
 *
 * The ordering is partial. `unordered` means the two have no order between
 * them, which is what a NaN is, and all four comparisons are false for such a
 * pair. Nothing at all is returned when the comparison cannot be made from
 * what is known, which a Null operand and a pair of unlike types both are,
 * and all four are then Null.
 *
 * @throw TypedValueException if neither value belongs to the ordering.
 */
inline std::optional<std::partial_ordering> Compare(const TypedValue &a, const TypedValue &b) {
  // Two values of one admitted type are the common case and the whole answer.
  if (a.type() == b.type()) {
    if (auto const order = ComparePayload(a, b)) return order;

    if (a.IsList()) {
      // Element by element from the start, in dictionary order.
      auto const &lhs = a.UnsafeValueList();
      auto const &rhs = b.UnsafeValueList();
      auto const common = std::min(lhs.size(), rhs.size());
      for (size_t i = 0; i != common; ++i) {
        auto const order = Compare(lhs[i], rhs[i]);
        // A pair the ordering cannot decide, or has no place for, leaves the
        // lists undecided as well.
        if (!order || *order == std::partial_ordering::unordered) return std::nullopt;
        if (*order != std::partial_ordering::equivalent) return order;
      }
      // One list is the start of the other, and the shorter comes first
      // whatever the element that would have followed it is. That element is
      // never compared against, so a Null there decides nothing.
      return lhs.size() <=> rhs.size();
    }

    // A Null is admitted but orders against nothing, itself included.
    if (a.IsNull()) return std::nullopt;
    // Anything else of one type has no order comparability will give.
    throw TypedValueException("Invalid 'less' operand types({} + {})", a.type(), b.type());
  }

  // Unlike types. A Null still answers Null, and a pair the ordering has no
  // place for at all still raises, but a pair merely unlike does neither.
  // Whether the ordering places a value's type at all. ComparePayload answers
  // for exactly the types it does, so asking it about a value against itself is
  // that question.
  auto const admitted = [](const TypedValue &value) {
    return value.IsNull() || ComparePayload(value, value).has_value();
  };
  if (!admitted(a) || !admitted(b)) {
    if (is_canonical(a.type()) || is_canonical(b.type())) return std::nullopt;
    throw TypedValueException("Invalid 'less' operand types({} + {})", a.type(), b.type());
  }

  if (a.IsNull() || b.IsNull()) return std::nullopt;
  // Both belong to the ordering but are unlike, and numbers are the only unlike
  // pair with an order between them.
  if (!(a.IsNumeric() && b.IsNumeric())) return std::nullopt;
  return ToDouble(a) <=> ToDouble(b);
}

/** Reads a comparison the way one operator asks it, carrying `a`'s memory resource. */
template <typename Reading>
inline TypedValue FromComparison(const TypedValue &a, std::optional<std::partial_ordering> order, Reading reading) {
  if (!order) return TypedValue(a.get_allocator());
  return TypedValue(reading(*order), a.get_allocator());
}

}  // namespace memgraph::query::relations::comparability

namespace memgraph::query {

// The presentation surface. Defined here rather than in the class so that the
// relation these four read is inlined with them: a filter asks one of these once
// per row.

/**
 * Compare TypedValues and return true, false or Null.
 *
 * Null is returned if either of the two values is Null.
 * The resulting value uses the same MemoryResource as the left hand side
 * argument.
 *
 * @throw TypedValueException if the values cannot be compared, i.e. they are
 *        not either Null, numeric or a character string type.
 */
inline TypedValue operator<(const TypedValue &a, const TypedValue &b) {
  return relations::comparability::FromComparison(
      a, relations::comparability::Compare(a, b), [](auto order) { return std::is_lt(order); });
}

/**
 * Compare TypedValues and return true, false or Null.
 *
 * Null is returned if either of the two values is Null.
 * The resulting value uses the same MemoryResource as the left hand side
 * argument.
 *
 * @throw TypedValueException if the values cannot be compared, i.e. they are
 *        not either Null, numeric or a character string type.
 */
inline TypedValue operator<=(const TypedValue &a, const TypedValue &b) {
  return relations::comparability::FromComparison(
      a, relations::comparability::Compare(a, b), [](auto order) { return std::is_lteq(order); });
}

/**
 * Compare TypedValues and return true, false or Null.
 *
 * Null is returned if either of the two values is Null.
 * The resulting value uses the same MemoryResource as the left hand side
 * argument.
 *
 * @throw TypedValueException if the values cannot be compared, i.e. they are
 *        not either Null, numeric or a character string type.
 */
inline TypedValue operator>(const TypedValue &a, const TypedValue &b) {
  return relations::comparability::FromComparison(
      a, relations::comparability::Compare(a, b), [](auto order) { return std::is_gt(order); });
}

/**
 * Compare TypedValues and return true, false or Null.
 *
 * Null is returned if either of the two values is Null.
 * The resulting value uses the same MemoryResource as the left hand side
 * argument.
 *
 * @throw TypedValueException if the values cannot be compared, i.e. they are
 *        not either Null, numeric or a character string type.
 */
inline TypedValue operator>=(const TypedValue &a, const TypedValue &b) {
  return relations::comparability::FromComparison(
      a, relations::comparability::Compare(a, b), [](auto order) { return std::is_gteq(order); });
}

}  // namespace memgraph::query
