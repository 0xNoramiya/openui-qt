// SPDX-License-Identifier: MIT
#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "test.hpp"

using namespace openui;

TEST("smoke: a one-line program parses") {
    Parser p(builtinSchema());
    auto r = p.parse("x = 1");
    CHECK(r != nullptr);
    CHECK_EQ(r->meta.statementCount, std::size_t(1));
}
