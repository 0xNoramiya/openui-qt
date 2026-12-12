// SPDX-License-Identifier: MIT
// Internal: schema-aware materialization and validation (lang-core parser/materialize.ts and
// parser/validation.ts).
#pragma once

#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "openui/parser.hpp"

namespace openui::detail {

struct MatCtx {
    const std::unordered_map<std::string, AstPtr>* syms = nullptr;
    const CompiledSchema* cat = nullptr;  // null in runtime checks
    std::vector<ValidationError>* errors = nullptr;
    std::vector<std::string>* unres = nullptr;
    std::unordered_set<std::string> visited;
    bool partial = false;
    std::optional<std::string> currentStatementId;
    /// Value statements not reached yet (orphan tracking); null when not tracked.
    std::unordered_set<std::string>* unreached = nullptr;
    std::unordered_map<std::string, Value> memo;
};

/// Result of validating a value: `invalid` (lang-core's INVALID symbol), else the value to use
/// (undefined means "omit"), identical to the input when nothing changed.
struct VRes {
    bool invalid = false;
    Value value;
};

VRes validateSchemaValue(const Value& value, const Value& schema, const std::string& component, const std::string& path,
                         MatCtx& ctx);
/// default → it; required → invalid; optional → undefined (omit).
VRes resolveInvalidValue(bool required, const Value& defaultValue);

void pushIssue(MatCtx& ctx, const std::string& component, const std::string& path, const std::string& code,
               const std::string& message, bool warning = false);
std::string buildParamsSignature(const std::string& component, const std::vector<ParamDef>& params);
std::string typeMismatchMessage(const std::string& path, const std::string& expected, const std::string& actual);

Value schemaDefault(const Value& property);

AstEntries nameArgs(const std::vector<AstPtr>& args, const std::vector<ParamDef>& params);

Value materializeValue(const AstPtr& node, MatCtx& ctx);
AstPtr materializeExpr(const AstPtr& node, MatCtx& ctx);
bool containsDynamicValue(const Value& v);
ElementPtr withStatementId(const ElementPtr& el, const std::string& id);

/// `{a:1}` style lookup in a schema object.
const Value* field(const Value& schema, std::string_view key);

}  // namespace openui::detail
