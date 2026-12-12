// SPDX-License-Identifier: MIT
// Parsing OpenUI Lang against a library schema (lang-core parser/parser.ts, materialize.ts,
// validation.ts). Batch and streaming parsers produce the same ParseResult.
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "openui/ast.hpp"
#include "openui/value.hpp"

namespace openui {

/// One positional parameter of a component, function or action.
struct ParamDef {
    std::string name;
    bool required = false;
    Value defaultValue;  // undefined: none
    Value schema;        // undefined: unconstrained
};

struct CallDef {
    enum class Kind { Function, Action };
    Kind kind = Kind::Function;
    std::vector<ParamDef> params;
    bool builtin = false;
    bool lazy = false;
};

/// lang-core's `ParamMap`: components in schema order plus the call registry.
struct CompiledSchema {
    std::vector<std::string> componentOrder;
    std::unordered_map<std::string, std::vector<ParamDef>> components;
    std::unordered_map<std::string, CallDef> callDefs;
    /// `schema.actions`, kept for runtime checks of custom actions.
    Value actions;
    /// `schema.functions` (description, params, returns).
    Value functions;

    [[nodiscard]] const std::vector<ParamDef>* component(std::string_view name) const;
    [[nodiscard]] const CallDef* call(std::string_view name) const;
};

/// Compile a library JSON Schema (`library.toJSONSchema()`, `openui generate --json-schema`).
std::shared_ptr<const CompiledSchema> compileSchema(const Value& schema);
/// Only the built-in calls, no components.
std::shared_ptr<const CompiledSchema> builtinSchema();

struct ValidationError {
    std::string code;
    std::string component;
    std::string path;
    std::string message;
    std::optional<std::string> statementId;
    bool warning = false;  // severity: "warning"
};

struct QueryStatementInfo {
    std::string statementId;
    AstPtr toolAst, argsAst, defaultsAst, refreshAst;
    std::vector<std::string> deps;
    std::vector<std::string> waitFor;
    bool complete = true;
};

struct MutationStatementInfo {
    std::string statementId;
    AstPtr toolAst, argsAst;
};

struct ParseResult {
    ElementPtr root;
    AstPtr rootExpression;
    struct Meta {
        bool incomplete = true;
        std::vector<std::string> unresolved;
        std::vector<std::string> orphaned;
        std::size_t statementCount = 0;
        std::vector<ValidationError> errors;
    } meta;
    Object stateDeclarations;
    std::vector<QueryStatementInfo> queryStatements;
    std::vector<MutationStatementInfo> mutationStatements;
    /// Statements by name as parsed (for tooling).
    std::vector<std::pair<std::string, AstPtr>> statements;
};
using ParseResultPtr = std::shared_ptr<const ParseResult>;

/// lang-core's JSON shape of a ValidationError and of a whole ParseResult.
Value toValue(const ValidationError& e);
Value toValue(const ParseResult& r);

/// Fence extraction (language.md §1.2).
std::string stripFences(std::string_view input);
/// trim → stripFences → stripComments → trim.
std::string preprocess(std::string_view input);

/// Batch parser.
class Parser {
public:
    Parser(std::shared_ptr<const CompiledSchema> schema, std::string rootName = {});
    [[nodiscard]] ParseResultPtr parse(std::string_view input) const;
    [[nodiscard]] const CompiledSchema& schema() const { return *schema_; }
    [[nodiscard]] const std::string& rootName() const { return root_; }

private:
    std::shared_ptr<const CompiledSchema> schema_;
    std::string root_;
};

/// Streaming parser: completed statements are parsed once; only the pending tail is re-parsed.
class StreamParser {
public:
    StreamParser(std::shared_ptr<const CompiledSchema> schema, std::string rootName = {});
    ~StreamParser();
    StreamParser(const StreamParser&) = delete;
    StreamParser& operator=(const StreamParser&) = delete;

    /// Append a chunk. `complete` ends the stream.
    ParseResultPtr push(std::string_view chunk, bool complete = false);
    /// Set the whole text; appends the delta or resets when the text was replaced.
    ParseResultPtr set(std::string_view fullText, bool complete = false);
    /// The current result without new data.
    ParseResultPtr result(bool complete = false);
    void reset();

    /// Statistics for benchmarks: completed statements parsed so far, bytes rescanned last call.
    [[nodiscard]] std::size_t completedStatements() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

}  // namespace openui
