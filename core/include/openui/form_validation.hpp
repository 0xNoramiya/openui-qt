// SPDX-License-Identifier: MIT
// Form field validation rules (lang-core utils/validation.ts).
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "openui/value.hpp"

namespace openui {

struct ParsedRule {
    std::string type;
    Value arg;  // undefined, number or string
};

using ValidatorFn = std::function<std::optional<std::string>(const Value& value, const Value& arg)>;
using ValidatorMap = std::unordered_map<std::string, ValidatorFn>;

/// "min:8" → {min, 8}; "pattern:^a" → {pattern, "^a"}; "required" → {required}.
ParsedRule parseRule(const std::string& rule);
/// An array of rule strings.
std::vector<ParsedRule> parseRules(const Value& rules);
/// `{ required: true, minLength: 5 }` (false and null values skipped).
std::vector<ParsedRule> parseStructuredRules(const Value& rules);

/// The built-in validators: required, email, url, numeric, min, max, minLength, maxLength, pattern.
const ValidatorMap& builtInValidators();

/// The first error message, or nullopt when the value passes. Custom validators win over built-ins;
/// unknown rule types are skipped.
std::optional<std::string> validate(const Value& value, const std::vector<ParsedRule>& rules,
                                    const ValidatorMap* custom = nullptr);

}  // namespace openui
