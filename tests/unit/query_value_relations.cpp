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

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "storage/v2/name_id_mapper.hpp"
#include "storage/v2/point.hpp"
#include "storage/v2/property_value.hpp"
#include "storage/v2/temporal.hpp"

#include "query/relations/agreement.hpp"
#include "query/relations/comparability.hpp"
#include "query/relations/equality.hpp"
#include "query/relations/equivalence.hpp"
#include "query/relations/orderability.hpp"

namespace memgraph::query::tests {
namespace {

using memgraph::query::TypedValue;
namespace orderability = memgraph::query::relations::orderability;
namespace equivalence = memgraph::query::relations::equivalence;

/// The types orderability places, one value of each, written in the order the
/// relation is meant to put them. Graph, VirtualGraph and Function are absent
/// because no order is defined over them.
std::vector<TypedValue> OrderedSample() {
  return {
      TypedValue(std::vector<TypedValue>{TypedValue(1)}),  // List
      TypedValue("string"),
      TypedValue(true),
      TypedValue(int64_t{42}),
      TypedValue(),  // Null
  };
}

TEST(Orderability, PlacesEveryPairOfUnlikeTypes) {
  auto const sample = OrderedSample();
  for (auto const &a : sample) {
    for (auto const &b : sample) {
      // Nothing is left unplaced; a weak ordering has no such state to return.
      auto const order = orderability::Compare(a, b);
      EXPECT_TRUE(std::is_lt(order) || std::is_gt(order) || order == std::weak_ordering::equivalent);
    }
  }
}

TEST(Orderability, SampleIsInAscendingOrder) {
  auto const sample = OrderedSample();
  for (size_t i = 1; i < sample.size(); ++i) {
    EXPECT_TRUE(std::is_lt(orderability::Compare(sample[i - 1], sample[i])))
        << "index " << i - 1 << " should sort before " << i;
  }
}

TEST(Orderability, IsAntisymmetric) {
  auto const sample = OrderedSample();
  for (auto const &a : sample) {
    for (auto const &b : sample) {
      auto const forward = orderability::Compare(a, b);
      auto const backward = orderability::Compare(b, a);
      EXPECT_EQ(std::is_lt(forward), std::is_gt(backward));
      EXPECT_EQ(std::is_gt(forward), std::is_lt(backward));
    }
  }
}

TEST(Orderability, IsTransitive) {
  auto const sample = OrderedSample();
  for (auto const &a : sample) {
    for (auto const &b : sample) {
      for (auto const &c : sample) {
        if (std::is_lt(orderability::Compare(a, b)) && std::is_lt(orderability::Compare(b, c))) {
          EXPECT_TRUE(std::is_lt(orderability::Compare(a, c)));
        }
      }
    }
  }
}

TEST(Orderability, PlacesNaNAfterEveryNumber) {
  auto const nan = TypedValue(std::numeric_limits<double>::quiet_NaN());
  for (auto const &number :
       {TypedValue(int64_t{0}), TypedValue(-1.5), TypedValue(std::numeric_limits<double>::infinity())}) {
    EXPECT_TRUE(std::is_gt(orderability::Compare(nan, number)));
    EXPECT_TRUE(std::is_lt(orderability::Compare(number, nan)));
  }
}

TEST(Orderability, PlacesTwoNaNsAlongsideOneAnother) {
  auto const nan = TypedValue(std::numeric_limits<double>::quiet_NaN());
  EXPECT_EQ(orderability::Compare(nan, nan), std::weak_ordering::equivalent);
}

TEST(Orderability, PlacesNullAfterEverything) {
  auto const null = TypedValue();
  for (auto const &value : OrderedSample()) {
    if (value.IsNull()) continue;
    EXPECT_TRUE(std::is_gt(orderability::Compare(null, value)));
  }
  EXPECT_EQ(orderability::Compare(null, null), std::weak_ordering::equivalent);
}

TEST(Orderability, OrdersIntegersAgainstDoublesAsNumbers) {
  // Both share one rank, so the ordering reads their values rather than their
  // types.
  EXPECT_TRUE(std::is_lt(orderability::Compare(TypedValue(int64_t{1}), TypedValue(1.5))));
  EXPECT_TRUE(std::is_gt(orderability::Compare(TypedValue(int64_t{2}), TypedValue(1.5))));
  EXPECT_EQ(orderability::Compare(TypedValue(int64_t{2}), TypedValue(2.0)), std::weak_ordering::equivalent);
}

TEST(Orderability, SortsAMixedColumnWithoutRaising) {
  auto values = OrderedSample();
  std::ranges::reverse(values);
  // Sorting is the property the relation exists for, and it is undefined
  // behaviour unless the relation is a strict weak ordering.
  std::ranges::sort(values,
                    [](TypedValue const &a, TypedValue const &b) { return std::is_lt(orderability::Compare(a, b)); });
  auto const expected = OrderedSample();
  for (size_t i = 0; i != values.size(); ++i) {
    EXPECT_EQ(orderability::Compare(values[i], expected[i]), std::weak_ordering::equivalent) << "at index " << i;
  }
}

// The boundary between equality and equivalence.
//
// The two relations agree everywhere except over a Null, and three lookup
// structures in the engine match by equivalence while being asked an equality
// question. Whether they may answer is exactly whether the two agree for the
// value in hand.

/// Values carrying no Null anywhere, for which the two relations must agree.
std::vector<TypedValue> Agreeing() {
  auto map = std::map<std::string, TypedValue>{};
  map.emplace("k", TypedValue(int64_t{1}));
  return {
      TypedValue(int64_t{1}),
      TypedValue(1.0),
      TypedValue("a"),
      TypedValue(true),
      TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1}), TypedValue(int64_t{2})}),
      TypedValue(std::move(map)),
  };
}

/// Values carrying a Null somewhere, for which they need not.
std::vector<TypedValue> Disagreeing() {
  auto map = std::map<std::string, TypedValue>{};
  map.emplace("k", TypedValue());
  return {
      TypedValue(),
      TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1}), TypedValue()}),
      TypedValue(std::move(map)),
      TypedValue(std::vector<TypedValue>{TypedValue(std::vector<TypedValue>{TypedValue()})}),
  };
}

TEST(RelationAgreement, HoldsForAValueCarryingNoNull) {
  for (auto const &value : Agreeing()) {
    EXPECT_TRUE(relations::EqualityAgreesWithEquivalence(value));
  }
}

TEST(RelationAgreement, FailsForAValueCarryingANullAnywhere) {
  for (auto const &value : Disagreeing()) {
    EXPECT_FALSE(relations::EqualityAgreesWithEquivalence(value));
  }
}

TEST(RelationAgreement, FailsForAValueCarryingANaNAnywhere) {
  // A NaN is the other value the relations part company over: equality reads it
  // as different from itself, while the order and equivalence hold two of them
  // alike. A structure keyed by the order cannot answer for one either.
  auto const nan = std::numeric_limits<double>::quiet_NaN();
  auto nested = std::map<std::string, TypedValue>{};
  nested.emplace("k", TypedValue(nan));
  std::vector<TypedValue> const carrying{
      TypedValue(nan),
      TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1}), TypedValue(nan)}),
      TypedValue(std::move(nested)),
  };
  for (auto const &value : carrying) {
    EXPECT_FALSE(relations::EqualityAgreesWithEquivalence(value));
  }
}

TEST(RelationAgreement, WhereItHoldsTheTwoRelationsAnswerAlike) {
  // The property the lookup structures rely on: given it, a set keyed by
  // equivalence may answer a question asked by equality.
  auto const values = Agreeing();
  for (auto const &a : values) {
    for (auto const &b : values) {
      ASSERT_TRUE(relations::EqualityAgreesWithEquivalence(a) && relations::EqualityAgreesWithEquivalence(b));
      auto const by_equality = a == b;
      ASSERT_FALSE(by_equality.IsNull()) << "equality left an answer open where the two agree";
      EXPECT_EQ(by_equality.ValueBool(), TypedValue::BoolEqual{}(a, b));
    }
  }
}

TEST(RelationAgreement, WhereItFailsTheTwoRelationsCanDisagree) {
  // The case that makes the guard load-bearing rather than defensive: two lists
  // alike but for a Null are equivalent, while equality cannot tell them apart
  // and answers Null. A set keyed by equivalence would report a match here.
  auto const lhs = TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1}), TypedValue()});
  auto const rhs = TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1}), TypedValue()});

  EXPECT_FALSE(relations::EqualityAgreesWithEquivalence(lhs));
  EXPECT_TRUE(TypedValue::BoolEqual{}(lhs, rhs));
  EXPECT_TRUE((lhs == rhs).IsNull());
}

TEST(RelationAgreement, EquivalentValuesHashAlike) {
  // The invariant pairing Hash with Equivalent, and the reason the two are
  // declared together: a change to one that is not made to the other is silent
  // until a lookup misses.
  auto const pairs = std::vector<std::pair<TypedValue, TypedValue>>{
      {TypedValue(int64_t{1}), TypedValue(int64_t{1})},
      {TypedValue("a"), TypedValue("a")},
      {TypedValue(), TypedValue()},
      {TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1}), TypedValue()}),
       TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1}), TypedValue()})},
  };
  for (auto const &[a, b] : pairs) {
    ASSERT_TRUE(TypedValue::BoolEqual{}(a, b));
    EXPECT_EQ(TypedValue::Hash{}(a), TypedValue::Hash{}(b));
  }
}

TEST(Equivalence, HoldsTwoNaNsEquivalent) {
  auto const nan = TypedValue(std::numeric_limits<double>::quiet_NaN());
  EXPECT_TRUE(equivalence::Equivalent(nan, nan));
  EXPECT_FALSE(equivalence::Equivalent(nan, TypedValue(1.0)));
}

TEST(Equivalence, HoldsTwoNaNsInsideAContainerEquivalent) {
  auto const nan = std::numeric_limits<double>::quiet_NaN();
  auto const lhs = TypedValue(std::vector<TypedValue>{TypedValue(nan)});
  auto const rhs = TypedValue(std::vector<TypedValue>{TypedValue(nan)});
  EXPECT_TRUE(equivalence::Equivalent(lhs, rhs));
}

TEST(Equivalence, HoldsNaNsOfEitherSignEquivalentAndHashingAlike) {
  // A NaN carries a sign, and dividing or rooting into one can produce either.
  // Holding them equivalent obliges the hash to place them in one bucket, or a
  // set keyed by the relation keeps both.
  auto const positive = TypedValue(std::numeric_limits<double>::quiet_NaN());
  auto const negative = TypedValue(-std::numeric_limits<double>::quiet_NaN());
  EXPECT_TRUE(equivalence::Equivalent(positive, negative));
  EXPECT_EQ(TypedValue::Hash{}(positive), TypedValue::Hash{}(negative));
}

TEST(Equivalence, SeparatesANaNFromANull) {
  auto const nan = TypedValue(std::numeric_limits<double>::quiet_NaN());
  EXPECT_FALSE(equivalence::Equivalent(nan, TypedValue()));
}

// Comparability, which the four ordered comparisons each read. Asserted against
// the relation rather than through the operators, so the two kinds of non-answer
// it gives are told apart: `unordered`, which every comparison reads as false,
// and nothing at all, which every comparison reads as Null.
namespace comparability = memgraph::query::relations::comparability;

TEST(Comparability, LeavesNaNUnorderedRatherThanUnanswered) {
  auto const nan = TypedValue(std::numeric_limits<double>::quiet_NaN());
  auto const order = comparability::Compare(nan, TypedValue(1.0));
  ASSERT_TRUE(order.has_value()) << "a NaN is comparable, it just has no place in the order";
  EXPECT_EQ(*order, std::partial_ordering::unordered);
}

TEST(Comparability, AnswersNothingForANullOperand) {
  EXPECT_FALSE(comparability::Compare(TypedValue(), TypedValue(int64_t{1})).has_value());
  EXPECT_FALSE(comparability::Compare(TypedValue(int64_t{1}), TypedValue()).has_value());
  EXPECT_FALSE(comparability::Compare(TypedValue(), TypedValue()).has_value());
}

TEST(Comparability, AnswersNothingForUnlikeTypes) {
  // Unlike orderability, which places every pair, comparability declines.
  EXPECT_FALSE(comparability::Compare(TypedValue(int64_t{1}), TypedValue("a")).has_value());
  EXPECT_FALSE(comparability::Compare(TypedValue(true), TypedValue(int64_t{1})).has_value());
}

TEST(Comparability, OrdersTheNumbersAgainstOneAnother) {
  auto const order = comparability::Compare(TypedValue(int64_t{1}), TypedValue(1.5));
  ASSERT_TRUE(order.has_value());
  EXPECT_TRUE(std::is_lt(*order));
}

TEST(Comparability, OrdersListsElementByElement) {
  auto const shorter = TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1})});
  auto const longer = TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1}), TypedValue(int64_t{2})});
  auto const order = comparability::Compare(shorter, longer);
  ASSERT_TRUE(order.has_value());
  EXPECT_TRUE(std::is_lt(*order)) << "a list that is the start of another comes first";
}

// The relations, checked over every type rather than over a sample.
//
// A type added to TypedValue::Type already fails to compile until each relation
// places it, because every relation switches exhaustively. What that does not
// reach is whether the placements are consistent with one another, which is
// what the properties below assert. Driving them from Representative puts the
// new type into all of them at once.

using memgraph::storage::Enum;
using memgraph::storage::EnumTypeId;
using memgraph::storage::EnumValueId;
using memgraph::storage::Point2d;
using memgraph::storage::Point3d;
using enum memgraph::storage::CoordinateReferenceSystem;

/// One value of the given type, or nothing where this suite cannot supply one.
///
/// Exhaustive by design: adding a type will not compile until it is placed here,
/// which is the point. Two groups answer nothing, for different reasons, and
/// both are named rather than omitted.
std::optional<TypedValue> Representative(TypedValue::Type type) {
  switch (type) {
    using enum TypedValue::Type;
    case Null:
      return TypedValue();
    case Bool:
      return TypedValue(true);
    case Int:
      return TypedValue(int64_t{42});
    case Double:
      return TypedValue(3.5);
    case String:
      return TypedValue("s");
    case List:
      return TypedValue(std::vector<TypedValue>{TypedValue(int64_t{1})});
    case Map: {
      auto entries = std::map<std::string, TypedValue>{};
      entries.emplace("k", TypedValue(int64_t{1}));
      return TypedValue(std::move(entries));
    }
    case Date:
      return TypedValue(memgraph::utils::Date{std::chrono::microseconds{86'400'000'000}});
    case LocalTime:
      return TypedValue(memgraph::utils::LocalTime{int64_t{3'600'000'000}});
    case LocalDateTime:
      return TypedValue(memgraph::utils::LocalDateTime{int64_t{86'400'000'000}});
    case ZonedDateTime:
      return TypedValue(memgraph::utils::ZonedDateTime{
          std::chrono::sys_time<std::chrono::microseconds>{std::chrono::microseconds{86'400'000'000}},
          memgraph::utils::Timezone{std::chrono::minutes{0}}});
    case Duration:
      return TypedValue(memgraph::utils::Duration{1'000'000});
    case Enum:
      return TypedValue(memgraph::storage::Enum{EnumTypeId{2}, EnumValueId{42}});
    case Point2d:
      return TypedValue(memgraph::storage::Point2d{Cartesian_2d, 1.0, 2.0});
    case Point3d:
      return TypedValue(memgraph::storage::Point3d{Cartesian_3d, 1.0, 2.0, 3.0});

    // Building one needs a storage accessor, which this suite deliberately does
    // without so that a relation can be exercised apart from a database. The
    // plan-level suites cover the relations over these.
    case Vertex:
    case Edge:
    case Path:
    case VirtualEdge:
    case VirtualNode:
      return std::nullopt;

    // No relation places these; each raises rather than comparing.
    case Graph:
    case VirtualGraph:
    case Function:
      return std::nullopt;
  }
}

/// Every type, so the properties below run over all of them.
///
/// The exhaustive switch above is what forces a new type to be considered; this
/// list still has to be extended by hand when one is added at the end, which the
/// assertion below catches only for a type added anywhere else.
constexpr std::array kAllTypes{
    TypedValue::Type::Null,          TypedValue::Type::Bool,          TypedValue::Type::Int,
    TypedValue::Type::Double,        TypedValue::Type::String,        TypedValue::Type::List,
    TypedValue::Type::Map,           TypedValue::Type::Vertex,        TypedValue::Type::Edge,
    TypedValue::Type::Path,          TypedValue::Type::Date,          TypedValue::Type::LocalTime,
    TypedValue::Type::LocalDateTime, TypedValue::Type::ZonedDateTime, TypedValue::Type::Duration,
    TypedValue::Type::Graph,         TypedValue::Type::VirtualGraph,  TypedValue::Type::Function,
    TypedValue::Type::Enum,          TypedValue::Type::Point2d,       TypedValue::Type::Point3d,
    TypedValue::Type::VirtualEdge,   TypedValue::Type::VirtualNode};
static_assert(kAllTypes.size() == static_cast<size_t>(TypedValue::Type::VirtualNode) + 1,
              "a type was added; extend kAllTypes so the relation properties cover it");

/// The representatives this suite can build, one per type.
std::vector<TypedValue> Representatives() {
  std::vector<TypedValue> values;
  for (auto const type : kAllTypes) {
    if (auto value = Representative(type)) values.push_back(std::move(*value));
  }
  return values;
}

// The order a value is kept in and the order a query sorts by.
//
// An index is ordered by the first and a sort by the second, and a plan that
// drops a sort because an index already returned its rows in order is sound
// only while the two are one order. Nothing but this holds them together.

/// One stored value of each type storage can hold, in no particular order.
std::vector<memgraph::storage::PropertyValue> StoredValues() {
  using memgraph::storage::PropertyValue;
  auto list = PropertyValue::list_t{};
  list.emplace_back(int64_t{1});
  list.emplace_back(int64_t{2});
  return {
      PropertyValue(),
      PropertyValue(false),
      PropertyValue(true),
      PropertyValue(int64_t{-3}),
      PropertyValue(int64_t{7}),
      PropertyValue(2.5),
      PropertyValue(-1.0),
      PropertyValue("a"),
      PropertyValue("zz"),
      PropertyValue(std::move(list)),
      // One temporal type only. Storage carries all four under a single type and
      // separates them by the enumeration they are declared in, while the query
      // layer gives each its own place, so the two disagree about a column
      // holding more than one of them. Sorting such a column through an index
      // is the one case this test cannot yet be widened to cover.
      PropertyValue(memgraph::storage::TemporalData{memgraph::storage::TemporalType::Date, 86'400'000'000}),
      PropertyValue(memgraph::storage::TemporalData{memgraph::storage::TemporalType::Date, 172'800'000'000}),
      PropertyValue(memgraph::storage::Point2d{Cartesian_2d, 1.0, 2.0}),
      PropertyValue(memgraph::storage::Point3d{Cartesian_3d, 1.0, 2.0, 3.0}),
  };
}

TEST(RelationProperties, AStoredValueAndAQueryValueAreKeptInOneOrder) {
  auto const stored = StoredValues();
  memgraph::storage::NameIdMapper mapper;

  std::vector<TypedValue> converted;
  converted.reserve(stored.size());
  for (auto const &value : stored) converted.emplace_back(value, &mapper);

  for (size_t i = 0; i != stored.size(); ++i) {
    for (size_t j = 0; j != stored.size(); ++j) {
      auto const by_storage = stored[i] <=> stored[j];
      auto const by_query = orderability::Compare(converted[i], converted[j]);
      EXPECT_EQ(by_storage, by_query)
          << "the two layers place " << converted[i].type() << " and " << converted[j].type()
          << " differently, so a sort dropped because an index supplied the order would be wrong";
    }
  }
}

TEST(RelationProperties, OrderabilityPlacesEveryPairOfTypes) {
  auto const values = Representatives();
  ASSERT_FALSE(values.empty());
  for (auto const &a : values) {
    for (auto const &b : values) {
      auto const order = orderability::Compare(a, b);
      EXPECT_TRUE(std::is_lt(order) || std::is_gt(order) || order == std::weak_ordering::equivalent)
          << "types " << static_cast<int>(a.type()) << " and " << static_cast<int>(b.type());
    }
  }
}

TEST(RelationProperties, OrderabilityIsAntisymmetricOverEveryType) {
  auto const values = Representatives();
  for (auto const &a : values) {
    for (auto const &b : values) {
      EXPECT_EQ(std::is_lt(orderability::Compare(a, b)), std::is_gt(orderability::Compare(b, a)))
          << "types " << static_cast<int>(a.type()) << " and " << static_cast<int>(b.type());
    }
  }
}

TEST(RelationProperties, OrderabilityIsTransitiveOverEveryType) {
  auto const values = Representatives();
  for (auto const &a : values) {
    for (auto const &b : values) {
      if (!std::is_lt(orderability::Compare(a, b))) continue;
      for (auto const &c : values) {
        if (std::is_lt(orderability::Compare(b, c))) {
          EXPECT_TRUE(std::is_lt(orderability::Compare(a, c)));
        }
      }
    }
  }
}

TEST(RelationProperties, EqualityAndEquivalenceAgreeWhereTheConditionHolds) {
  auto const values = Representatives();
  for (auto const &a : values) {
    if (!relations::EqualityAgreesWithEquivalence(a)) continue;
    for (auto const &b : values) {
      if (!relations::EqualityAgreesWithEquivalence(b)) continue;
      auto const by_equality = relations::equality::Equal(a, b);
      ASSERT_FALSE(by_equality.IsNull()) << "equality left an answer open for types " << static_cast<int>(a.type())
                                         << " and " << static_cast<int>(b.type())
                                         << ", where the condition says the two relations agree";
      EXPECT_EQ(by_equality.ValueBool(), TypedValue::BoolEqual{}(a, b));
    }
  }
}

TEST(RelationProperties, EquivalenceHoldsExactlyWhereOrderabilityPlacesTwoValuesAlike) {
  auto values = Representatives();
  ASSERT_FALSE(values.empty());
  // The two values the relations are defined to treat differently from one
  // another, which a representative per type does not reach.
  values.emplace_back(std::numeric_limits<double>::quiet_NaN());
  values.emplace_back(std::vector<TypedValue>{TypedValue(std::numeric_limits<double>::quiet_NaN())});

  for (auto const &a : values) {
    for (auto const &b : values) {
      auto const same_place = std::is_eq(orderability::Compare(a, b));
      EXPECT_EQ(same_place, equivalence::Equivalent(a, b))
          << "orderability and equivalence disagree about " << a.type() << " against " << b.type();
    }
  }
}

TEST(RelationProperties, EveryTypeHashesConsistentlyWithEquivalence) {
  for (auto const &value : Representatives()) {
    auto const copy = value;
    ASSERT_TRUE(TypedValue::BoolEqual{}(value, copy));
    EXPECT_EQ(TypedValue::Hash{}(value), TypedValue::Hash{}(copy)) << "type " << static_cast<int>(value.type());
  }
}

}  // namespace
}  // namespace memgraph::query::tests
