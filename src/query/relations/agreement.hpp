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
/// The relations openCypher defines over values differ only over the values
/// sitting outside them, a Null above all, and agree everywhere else. A
/// structure built on one of them and asked a question belonging to another is
/// sound exactly where they agree, which is what this answers.
#pragma once

#include "query/typed_value.hpp"

namespace memgraph::query::relations {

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
inline bool EqualityAgreesWithEquivalence(TypedValue const &value) { return !ContainsNull(value); }

}  // namespace memgraph::query::relations
