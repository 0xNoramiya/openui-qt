// SPDX-License-Identifier: MIT
// The wire error object (language.md §8.3) and the model-correction formatter.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "openui/value.hpp"

namespace openui {

struct ValidationError;

struct OpenUIError {
    std::string source;  // parser | runtime | query | mutation
    std::string code;
    std::string message;
    std::optional<std::string> statementId;
    std::optional<std::string> component;
    std::optional<std::string> path;
    std::optional<std::string> toolName;
    std::optional<std::string> hint;
    bool warning = false;  // severity: "warning"

    /// The JSON object, keys in lang-core's order.
    [[nodiscard]] Value toValue() const;
    [[nodiscard]] bool operator==(const OpenUIError& o) const;
};

/// lang-core `enrichErrors`: parser validation errors with hints.
std::vector<OpenUIError> enrichErrors(const std::vector<ValidationError>& errors, const Value& schema,
                                      const std::vector<std::string>& componentNames);

/// The JSON array of errors (what `onError` receives).
Value errorsToValue(const std::vector<OpenUIError>& errors);

/// The "fix these errors" user turn a host sends back to the model. Warnings are skipped.
/// Empty when nothing needs fixing.
std::string formatCorrectionMessage(const std::vector<OpenUIError>& errors);

}  // namespace openui
