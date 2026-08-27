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
/// Equality: one of the four relations openCypher defines over values, the one
/// `= <> IN` read.
///
/// It is three-valued. A comparison turning on a Null answers Null and decides
/// nothing, and a container holding one propagates that Null outwards rather
/// than calling two such containers equal. That is the whole of its difference
/// from equivalence, which holds a Null equivalent to a Null.
///
/// Alone among the four, this header names the relation without holding it. The
/// body builds a query value on every return path, and a query value's copy,
/// move and destructor are defined in typed_value.cpp; the body is only cheap
/// while it is compiled beside them. `Equal` is therefore a name for
/// `operator==` rather than the function it calls.
#pragma once

#include "query/typed_value.hpp"

namespace memgraph::query::relations::equality {

/// Whether two values are equal, as a value carrying true, false or Null.
inline TypedValue Equal(const TypedValue &a, const TypedValue &b) { return a == b; }

}  // namespace memgraph::query::relations::equality
