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
#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "query/relations/agreement.hpp"
#include "query/relations/comparability.hpp"
#include "query/relations/equivalence.hpp"
#include "query/relations/orderability.hpp"

namespace memgraph::query::tests {
namespace {

using memgraph::query::TypedValue;
namespace orderability = memgraph::query::relations::orderability;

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

}  // namespace
}  // namespace memgraph::query::tests
