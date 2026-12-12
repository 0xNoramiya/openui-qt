// SPDX-License-Identifier: MIT
// Incremental editing (lang-core parser/merge.ts) and tree → source serialization
// (parser/serialize.ts).
#pragma once

#include <string>
#include <string_view>

#include "openui/ast.hpp"
#include "openui/parser.hpp"
#include "openui/value.hpp"

namespace openui {

/// Merge a patch into a program: patch statements replace existing ones by name, new ones are
/// appended, `name = null` deletes, and statements unreachable from `rootId` are dropped
/// ($state declarations are always kept). Fences around the patch are stripped.
std::string mergeStatements(std::string_view existing, std::string_view patch, std::string_view rootId = "root");

/// The prefix of `text` that holds only complete statements: a statement still running at the end
/// of the input (no newline at depth 0 after it yet) is cut. Used to merge a streaming patch
/// without letting its half-written last statement replace a finished one.
std::string completeStatements(std::string_view text);

/// Write an AST back as OpenUI Lang. Calls in `schema.callDefs` (other than Action) get `@`.
std::string serializeAst(const Ast& node, const CompiledSchema& schema);

/// Write an element tree back as a program (root first, then named children depth-first,
/// then non-null state declarations). Throws std::length_error for an action plan in the tree that
/// prints to more than json::kMaxSharedText as JSON (its expressions share parts: D16).
std::string jsonToOpenUI(const Element& root, const CompiledSchema& schema, const Object* stateDeclarations = nullptr);

}  // namespace openui
