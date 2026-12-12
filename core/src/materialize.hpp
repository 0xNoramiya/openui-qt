// SPDX-License-Identifier: MIT
// Internal: schema-aware materialization and validation (lang-core parser/materialize.ts and
// parser/validation.ts).
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "openui/parser.hpp"

namespace openui::detail {

/// Default for MatCtx::maxWork (valueWeight units). Real programs need far less: the 500-statement
/// report example materializes to about 5 000.
inline constexpr std::size_t kMaxMaterializedNodes = 250'000;

/// Testing: parses on this thread keep only lang-core's memo (MatCtx::referenceMemo), so the
/// tests and fuzzers can check the full memo against it, under this budget (MatCtx::maxWork).
inline thread_local bool tReferenceMemo = false;
inline thread_local std::size_t tMaxWork = kMaxMaterializedNodes;

/// A program's statements by name, numbered (for the memo's sets of statements).
struct Sym {
    AstPtr expr;
    std::size_t index = 0;
};
using Syms = std::unordered_map<std::string, Sym>;

struct MatCtx {
    const Syms* syms = nullptr;
    const CompiledSchema* cat = nullptr;  // null in runtime checks
    std::vector<ValidationError>* errors = nullptr;
    std::vector<std::string>* unres = nullptr;
    std::unordered_set<std::string> visited;
    bool partial = false;
    std::optional<std::string> currentStatementId;
    /// Value statements not reached yet (orphan tracking); null when not tracked.
    std::unordered_set<std::string>* unreached = nullptr;
    /// The memo. lang-core keeps a statement's result only when it resolved fully, and then
    /// reuses it wherever the statement is used again (a hit reports nothing). Any other statement
    /// it materializes again at every use, which is exponential in a chain of shared references:
    /// while streaming, the newest statement always refers to one that has not arrived yet. Those
    /// are memoized here too, with what materializing them again would report (`replay`), and
    /// with what decides whether it would come out the same (docs/SPEC_NOTES.md D17):
    ///  - which statements it reached (`touched`), and which of those it found already being
    ///    materialized, a reference cycle (`hits`): again under the statements now being
    ///    materialized, it reaches the same ones iff those are again exactly the `hits`;
    ///  - how many of them had a full result kept (`resolvedSeen`): one kept since would be
    ///    reused (as in lang-core) where it was materialized before. That should not arise (a
    ///    statement that met a cycle meets it wherever it is used, so it never resolves), but
    ///    exactness should not rest on that argument, and the check is one popcount per word.
    /// A use where no entry applies materializes the statement again, exactly as lang-core does,
    /// so a memo that keeps less (the caps below) costs time only. `referenceMemo` keeps only
    /// lang-core's memo; the tests compare the two.
    /// Sets of statements are bitsets over keys: 2 per statement, `expr:` and `value:`.
    using Keys = std::vector<std::uint64_t>;
    /// What materializing a statement again reports: unresolved names and issues, in order. A
    /// nested statement's own replay is shared, so handing it on costs nothing.
    struct Replay {
        struct Piece {
            std::string unres;
            std::optional<ValidationError> error;
            std::shared_ptr<const Replay> nested;
        };
        std::vector<Piece> pieces;
    };
    struct Memo {
        Value value;
        std::size_t work = 0;                  // what it costs again: see `work` below
        std::shared_ptr<const Replay> replay;  // null when it resolved fully
        std::size_t touched = 0;               // offsets of the sets in `memoSets`
        std::size_t hits = 0;
        std::size_t resolvedSeen = 0;
    };
    struct MemoSlot {
        std::optional<Memo> resolved;  // lang-core's memo
        std::vector<Memo> conditional;
    };
    std::unordered_map<std::string, MemoSlot> memo;
    std::size_t conditionalCount = 0;
    static constexpr std::size_t kMaxConditionalPerStatement = 8;
    static constexpr std::size_t kMaxConditional = 4096;
    bool referenceMemo = false;
    /// Words per set of keys (0 until the first reference), and the keys now being materialized
    /// and with a full result kept.
    std::size_t keyWords = 0;
    Keys visitedKeys;
    Keys resolvedKeys;
    /// One per statement being materialized, innermost last. Their `touched` sets lie in
    /// `touchedSets`, `keyWords` each in the same order, so that a frame allocates nothing.
    struct Frame {
        Replay log;
    };
    std::vector<Frame> frames;
    Keys touchedSets;
    /// The memo entries' sets, `keyWords` each (one buffer: an entry allocates nothing).
    Keys memoSets;
    [[nodiscard]] const std::uint64_t* memoSet(std::size_t at) const { return memoSets.data() + at; }
    [[nodiscard]] std::uint64_t* innermostTouched() { return touchedSets.data() + (frames.size() - 1) * keyWords; }
    /// Appends to the innermost statement's replay.
    void log(Replay::Piece piece) {
        if (!frames.empty()) frames.back().log.pieces.push_back(std::move(piece));
    }
    /// Nodes materialized so far (in valueWeight's units), counting a memoized statement at its
    /// full size each time it is used: the size of what lang-core materializes. Shared references make that exponential
    /// in the program's length, and while a reference is unresolved (streaming) lang-core does not memoize at all. Past
    /// `maxWork` the rest materializes as null and one `program-too-large` issue is reported (docs/SPEC_NOTES.md D17).
    std::size_t work = 0;
    std::size_t maxWork = kMaxMaterializedNodes;
    bool overBudget = false;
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
