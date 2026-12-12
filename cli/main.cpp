// SPDX-License-Identifier: MIT
// openui-parse: parse OpenUI Lang from stdin and print the normalized ParseResult as JSON.
//
//   openui-parse [--library FILE] [--root NAME] [--input FILE]
//                [--chunks FILE | --chunk-size N | --fuzz SEED] [--trace] [--check-stream]
//                [--compact]
//
// --library      a library JSON: either `{ root, schema }` or a bare JSON Schema
//                (`openui generate --json-schema`).
// --chunks       a JSON array of strings fed to the streaming parser in order.
// --chunk-size   split the input into N-code-point chunks and stream them.
// --fuzz         split the input at random code-point boundaries (seeded) and stream them.
// --trace        print one JSON line per chunk (the intermediate results), then the final one.
// --check-stream exit 3 when the final streamed result differs from the one-shot parse.
// --max-output   stop and exit 4 once the output passes N bytes (default 512 MiB). A materialized
//                expression shares subtrees, so its JSON can be exponentially longer than the
//                program; lang-core's JSON.stringify throws "Invalid string length" on those.
// --jsonl        batch mode for the conformance harness: each stdin line is a request
//                  {"op":"parse","input":S,"chunks"?:[S],"trace"?:B}  → {"result":R,"trace"?:[R]}
//                  {"op":"merge","existing":S,"patch":S}               → {"merged":S}
//                  {"op":"message","raw":S,"streaming":B}               → {"message":M}
//                  {"op":"bundle","response":S,"streaming":B}           → {"bundle":B}
//                  {"op":"build","content":S,"context"?,"attributes"?,"end"?} → {"built":S}
//                answered one line each, in order. A result whose JSON passes 256 MiB is answered
//                {"error":"result-too-large: …"}.

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "openui/edit.hpp"
#include "openui/json.hpp"
#include "openui/message.hpp"
#include "openui/parser.hpp"

namespace {

int usage() {
    std::fputs(
        "usage: openui-parse [--library FILE] [--root NAME] [--input FILE]\n"
        "                    [--chunks FILE | --chunk-size N | --fuzz SEED] [--trace] [--check-stream] [--compact]\n"
        "                    [--max-output BYTES]\n",
        stderr);
    return 2;
}

bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

/// Byte offsets of code-point starts (never splits a UTF-8 sequence).
std::vector<std::size_t> codePointStarts(const std::string& s) {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < s.size(); ++i)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) out.push_back(i);
    return out;
}

std::vector<std::string> splitEvery(const std::string& s, std::size_t n) {
    std::vector<std::string> out;
    const auto starts = codePointStarts(s);
    for (std::size_t i = 0; i < starts.size(); i += n) {
        const std::size_t from = starts[i];
        const std::size_t to = i + n < starts.size() ? starts[i + n] : s.size();
        out.push_back(s.substr(from, to - from));
    }
    return out;
}

std::vector<std::string> splitRandom(const std::string& s, std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uniform_int_distribution<std::size_t> len(1, 24);
    std::vector<std::string> out;
    const auto starts = codePointStarts(s);
    std::size_t i = 0;
    while (i < starts.size()) {
        const std::size_t n = len(rng);
        const std::size_t from = starts[i];
        const std::size_t to = i + n < starts.size() ? starts[i + n] : s.size();
        out.push_back(s.substr(from, to - from));
        i += n;
    }
    return out;
}

constexpr std::size_t kJsonlMaxBytes = std::size_t{256} << 20;

int runJsonl(const std::shared_ptr<const openui::CompiledSchema>& compiled, const std::string& rootName) {
    using namespace openui;
    const Parser batch(compiled, rootName);
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::string err;
        auto req = json::parse(line, &err);
        Object res;
        if (!req || !req->isObject()) {
            res.set("error", "bad request: " + err);
        } else {
            const Object& r = req->asObject();
            const std::string op = r.get("op").isString() ? r.get("op").asString() : "parse";
            const bool streaming = r.get("streaming").isBool() && r.get("streaming").asBool();
            if (op == "message") {
                const ParsedMessage m = parseMessage(r.get("raw").isString() ? r.get("raw").asString() : "", streaming);
                Object o;
                o.set("content", m.content);
                o.set("context", m.context);
                o.set("attributes", makeObject(m.attributes));
                o.set("end", m.end);
                res.set("message", makeObject(std::move(o)));
            } else if (op == "bundle") {
                const ResponseBundle b =
                    parseResponseBundle(r.get("response").isString() ? r.get("response").asString() : "", streaming);
                Object o;
                o.set("program", b.program);
                o.set("metadata", makeObject(b.metadata));
                Array names;
                for (const auto& n : b.scripts) names.emplace_back(n);
                o.set("scripts", makeArray(std::move(names)));
                o.set("complete", b.complete);
                o.set("isBundle", b.isBundle);
                if (b.error) o.set("error", *b.error);
                if (b.scriptRevision) o.set("scriptRevision", *b.scriptRevision);
                res.set("bundle", makeObject(std::move(o)));
            } else if (op == "build") {
                BuildMessageInput in;
                in.content = r.get("content").isString() ? r.get("content").asString() : "";
                in.context = r.get("context");
                if (r.get("attributes").isObject()) in.attributes = r.get("attributes").asObject();
                in.end = r.get("end").isBool() && r.get("end").asBool();
                res.set("built", buildMessage(in));
            } else if (op == "merge") {
                const std::string root = r.get("rootId").isString() ? r.get("rootId").asString() : "root";
                res.set("merged", mergeStatements(r.get("existing").asString(), r.get("patch").asString(), root));
            } else if (r.get("chunks").isArray()) {
                StreamParser sp(compiled, rootName);
                Array trace;
                const bool wantTrace = r.get("trace").isBool() && r.get("trace").asBool();
                for (const auto& c : r.get("chunks").asArray()) {
                    auto pr = sp.push(c.isString() ? c.asString() : std::string());
                    if (wantTrace) trace.push_back(toValue(*pr));
                }
                res.set("result", toValue(*sp.result(true)));
                if (wantTrace) res.set("trace", makeArray(std::move(trace)));
            } else {
                res.set("result", toValue(*batch.parse(r.get("input").isString() ? r.get("input").asString() : "")));
            }
        }
        // Bounded: the harness reads each answer as one line, and a result can print exponentially
        // longer than its program.
        std::ostringstream answer;
        json::StringifyOptions bounded;
        bounded.maxBytes = kJsonlMaxBytes;
        if (json::write(answer, makeObject(std::move(res)), bounded))
            std::cout << answer.view();
        else
            std::cout << R"({"error":"result-too-large: its JSON is over 256 MiB"})";
        std::cout << '\n' << std::flush;
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::string libraryPath, rootName, inputPath, chunksPath;
    std::size_t chunkSize = 0;
    std::size_t maxOutput = std::size_t{512} << 20;
    bool jsonl = false;
    bool fuzz = false, trace = false, checkStream = false, compact = false, rootSet = false;
    std::uint64_t seed = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if (a == "--library" || a == "--schema") {
            const char* v = next();
            if (!v) return usage();
            libraryPath = v;
        } else if (a == "--root") {
            const char* v = next();
            if (!v) return usage();
            rootName = v;
            rootSet = true;
        } else if (a == "--input") {
            const char* v = next();
            if (!v) return usage();
            inputPath = v;
        } else if (a == "--chunks") {
            const char* v = next();
            if (!v) return usage();
            chunksPath = v;
        } else if (a == "--chunk-size") {
            const char* v = next();
            if (!v) return usage();
            chunkSize = std::stoul(v);
        } else if (a == "--fuzz") {
            const char* v = next();
            if (!v) return usage();
            fuzz = true;
            seed = std::stoull(v);
        } else if (a == "--trace") {
            trace = true;
        } else if (a == "--check-stream") {
            checkStream = true;
        } else if (a == "--jsonl") {
            jsonl = true;
        } else if (a == "--max-output") {
            const char* v = next();
            if (!v) return usage();
            maxOutput = std::stoull(v);
        } else if (a == "--compact") {
            compact = true;
        } else if (a == "-h" || a == "--help") {
            usage();
            return 0;
        } else {
            return usage();
        }
    }

    openui::Value schema;
    if (!libraryPath.empty()) {
        std::string text, err;
        if (!readFile(libraryPath, text)) {
            std::fprintf(stderr, "openui-parse: cannot read %s\n", libraryPath.c_str());
            return 2;
        }
        auto lib = openui::json::parse(text, &err);
        if (!lib) {
            std::fprintf(stderr, "openui-parse: %s: %s\n", libraryPath.c_str(), err.c_str());
            return 2;
        }
        if (lib->isObject() && lib->asObject().has("schema")) {
            schema = lib->asObject().get("schema");
            const auto root = lib->asObject().get("root");
            if (!rootSet && root.isString()) rootName = root.asString();
        } else {
            schema = *lib;
        }
    }
    auto compiled = libraryPath.empty() ? openui::builtinSchema() : openui::compileSchema(schema);

    if (jsonl) return runJsonl(compiled, rootName);

    std::string input;
    if (!inputPath.empty()) {
        if (!readFile(inputPath, input)) {
            std::fprintf(stderr, "openui-parse: cannot read %s\n", inputPath.c_str());
            return 2;
        }
    } else if (chunksPath.empty()) {
        input.assign(std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>());
    }

    std::vector<std::string> chunks;
    bool streaming = false;
    if (!chunksPath.empty()) {
        std::string text, err;
        if (!readFile(chunksPath, text)) {
            std::fprintf(stderr, "openui-parse: cannot read %s\n", chunksPath.c_str());
            return 2;
        }
        auto arr = openui::json::parse(text, &err);
        if (!arr || !arr->isArray()) {
            std::fprintf(stderr, "openui-parse: %s: expected a JSON array of strings\n", chunksPath.c_str());
            return 2;
        }
        for (const auto& c : arr->asArray())
            if (c.isString()) chunks.push_back(c.asString());
        input.clear();
        for (const auto& c : chunks) input += c;
        streaming = true;
    } else if (chunkSize > 0) {
        chunks = splitEvery(input, chunkSize);
        streaming = true;
    } else if (fuzz) {
        chunks = splitRandom(input, seed);
        streaming = true;
    }

    openui::json::StringifyOptions opts;
    opts.indent = compact || trace ? 0 : 2;
    opts.maxBytes = maxOutput;
    auto tooLarge = [&] {
        std::cout << '\n' << std::flush;
        std::fprintf(stderr, "openui-parse: output passed --max-output (%zu bytes); stopped\n", maxOutput);
        return 4;
    };
    const openui::Parser batch(compiled, rootName);

    openui::ParseResultPtr result;
    if (streaming) {
        openui::StreamParser sp(compiled, rootName);
        for (const auto& c : chunks) {
            auto r = sp.push(c);
            if (trace) {
                if (!openui::json::write(std::cout, openui::toValue(*r), opts)) return tooLarge();
                std::cout << '\n';
            }
        }
        result = sp.result(true);
    } else {
        result = batch.parse(input);
    }
    // Streamed: a small program can materialize to an exponentially larger tree (references that
    // fan out), so the output is never held in memory as one string.
    const openui::Value outValue = openui::toValue(*result);
    if (!openui::json::write(std::cout, outValue, opts)) return tooLarge();
    std::cout << '\n';

    if (checkStream && streaming) {
        const openui::Value expected = openui::toValue(*batch.parse(input));
        if (!expected.deepEquals(outValue)) {
            std::fputs("openui-parse: streamed result differs from the one-shot parse\n", stderr);
            return 3;
        }
    }
    return 0;
}
