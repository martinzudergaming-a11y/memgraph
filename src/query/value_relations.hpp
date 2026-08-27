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
/// The relations openCypher defines over values, under the names it gives them.
///
/// There are four, and they differ only over the values that sit outside them:
/// a Null, a NaN, and a pair of unlike types. Everywhere else they agree, which
/// is why they are only comprehensible as a set. A relation answering a question
/// that belongs to one of the others is the defect this arrangement exists to
/// make visible.
///
/// * comparability, which `< <= > >=` each read.
/// * equality, which `= <> IN` read.
/// * equivalence, which DISTINCT and grouping read.
/// * orderability, which ORDER BY, min and max read.
///
/// Each has a header of its own, so a caller parses the relation it uses rather
/// than all four. This one is for a caller wanting them together. Comparability
/// and equality are still written against `TypedValue` directly and have no
/// header here yet.
#pragma once

#include "query/relations/agreement.hpp"
#include "query/relations/equivalence.hpp"
#include "query/relations/orderability.hpp"
