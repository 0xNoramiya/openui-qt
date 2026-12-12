// SPDX-License-Identifier: MIT
// Port of lang-core utils/__tests__/validation.test.ts.
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "openui/form_validation.hpp"
#include "runtime_test_support.hpp"
#include "test.hpp"

using namespace openui;
using openui_test::J;
using openui_test::N;
using openui_test::S;

namespace {

Value ruleValue(const ParsedRule& r) {
    Object o;
    o.set("type", r.type);
    if (!r.arg.isUndefined()) o.set("arg", r.arg);
    return makeObject(std::move(o));
}

std::string rulesJson(const std::vector<ParsedRule>& rules) {
    Array a;
    for (const auto& r : rules) a.push_back(ruleValue(r));
    return S(makeArray(std::move(a)));
}

ParsedRule rule(std::string type, Value arg = Value()) {
    return ParsedRule{std::move(type), std::move(arg)};
}

bool containsRule(const std::vector<ParsedRule>& rules, const ParsedRule& want) {
    return std::any_of(rules.begin(), rules.end(),
                       [&](const ParsedRule& r) { return S(ruleValue(r)) == S(ruleValue(want)); });
}

const std::optional<std::string> none;

}  // namespace

// ─── builtInValidators ───

TEST("validation: builtInValidators has all expected validators") {
    for (const char* name :
         {"required", "email", "url", "numeric", "min", "max", "minLength", "maxLength", "pattern"}) {
        auto it = builtInValidators().find(name);
        CHECK(it != builtInValidators().end());
        if (it != builtInValidators().end()) CHECK(static_cast<bool>(it->second));
    }
}

// ─── parseRules ───

TEST("validation: parseRules parses simple rule strings into ParsedRule objects") {
    CHECK_EQ(rulesJson(parseRules(J(R"(["required", "email"])"))), N(R"([{"type": "required"}, {"type": "email"}])"));
}

TEST("validation: parseRules parses rules with numeric arguments") {
    CHECK_EQ(rulesJson(parseRules(J(R"(["min:8", "maxLength:100"])"))),
             N(R"([{"type": "min", "arg": 8}, {"type": "maxLength", "arg": 100}])"));
}

TEST("validation: parseRules parses rules with string arguments") {
    CHECK_EQ(rulesJson(parseRules(J(R"(["pattern:^[a-z]+"])"))), N(R"([{"type": "pattern", "arg": "^[a-z]+"}])"));
}

TEST("validation: parseRules returns an empty array for non-array input") {
    CHECK(parseRules(nullptr).empty());
    CHECK(parseRules(Value()).empty());
    CHECK(parseRules("required").empty());
}

TEST("validation: parseRules filters out non-string entries") {
    CHECK_EQ(rulesJson(parseRules(J(R"(["required", 42, null, "email"])"))),
             N(R"([{"type": "required"}, {"type": "email"}])"));
}

// ─── validate ───

TEST("validation: validate returns error string for required on empty value") {
    CHECK_EQ(validate("", {rule("required")}), std::optional<std::string>("This field is required"));
}

TEST("validation: validate returns undefined when valid value passes required") {
    CHECK(validate("hello", {rule("required")}) == none);
}

TEST("validation: validate validates email format") {
    CHECK_EQ(validate("bad-email", {rule("email")}), std::optional<std::string>("Please enter a valid email"));
    CHECK(validate("test@email.com", {rule("email")}) == none);
}

TEST("validation: validate validates min/max with numeric arguments") {
    CHECK_EQ(validate(3, {rule("min", 5)}), std::optional<std::string>("Must be at least 5"));
    CHECK(validate(10, {rule("min", 5)}) == none);
    CHECK_EQ(validate(20, {rule("max", 10)}), std::optional<std::string>("Must be no more than 10"));
    CHECK(validate(5, {rule("max", 10)}) == none);
}

TEST("validation: validate stops on first error with multiple rules") {
    // Empty string triggers "required" first, not "email"
    CHECK_EQ(validate("", {rule("required"), rule("email")}), std::optional<std::string>("This field is required"));
}

TEST("validation: validate returns undefined when no rules match") {
    CHECK(validate("anything", {rule("nonExistentRule")}) == none);
}

// ─── parseStructuredRules ───

TEST("validation: parseStructuredRules parses an object of rules into ParsedRule array") {
    const auto result = parseStructuredRules(J(R"({"required": true, "minLength": 5})"));
    CHECK(containsRule(result, rule("required")));
    CHECK(containsRule(result, rule("minLength", 5)));
}

TEST("validation: parseStructuredRules skips false/undefined/null values") {
    Object o;
    o.set("required", true);
    o.set("email", false);
    o.set("max", Value());
    o.set("min", nullptr);
    CHECK_EQ(rulesJson(parseStructuredRules(makeObject(std::move(o)))), N(R"([{"type": "required"}])"));
}

TEST("validation: parseStructuredRules returns empty array for non-object input") {
    CHECK(parseStructuredRules(nullptr).empty());
    CHECK(parseStructuredRules(Value()).empty());
    CHECK(parseStructuredRules(makeArray({})).empty());
    CHECK(parseStructuredRules("string").empty());
}
