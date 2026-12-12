// SPDX-License-Identifier: MIT
// Port of lang-core runtime/__tests__/store.test.ts.
#include <algorithm>
#include <functional>
#include <string>

#include "openui/parser.hpp"
#include "openui/runtime_support.hpp"
#include "runtime_test_support.hpp"
#include "test.hpp"

using namespace openui;
using openui_test::J;
using openui_test::N;
using openui_test::S;

namespace {

// From an end-to-end chat run (issue #767): a long $ingredients list and a `@Each($dishes` tail.
const std::string PROGRAM = R"P(root = Col([shopping, copyButton, dinnerCards], 4)
$ingredients = ["500 g (about 1 lb) ground beef", "12 small tortillas or taco shells", "1 packet taco seasoning (about 28 g / 1 oz)", "1 small head lettuce", "2 medium tomatoes", "1 small onion", "150 g (about 1½ cups) shredded cheddar", "2 avocados", "200 g (about ¾ cup) salsa", "150 g (about ⅔ cup) sour cream", "2 limes"]
$checked = []
$dishes = [{name: "Lemon chicken pasta", time: "30 minutes"}, {name: "Chickpea and spinach curry", time: "35 minutes"}]
shopping = Card([Col(@Each($ingredients, "item", Pressable([Text(item)], @Set($checked, @Toggle($checked, item)), @Includes($checked, item))))])
copyButton = Button("Copy whole shopping list", @CopyToClipboard(@Join($ingredients, "\n")))
dinnerCards = Grid(@Each($dishes, "dish", Card([Title(dish.name), Button("Get recipe", @ToAssistant("Recipe for " + dish.name, {dishName: dish.name}))])))
)P";

std::shared_ptr<const CompiledSchema> emptySchema() {
    return compileSchema(J("{}"));
}

/// Streams PROGRAM in 20-byte steps, applying each parse to the store the way the renderers do.
void streamInto(Store& store, const std::function<void(const std::string&)>& onStep = {}) {
    StreamParser sp(emptySchema(), "Col");
    for (std::size_t end = 20; end < PROGRAM.size() + 20; end += 20) {
        const std::string text = PROGRAM.substr(0, std::min(end, PROGRAM.size()));
        store.initialize(sp.set(text)->stateDeclarations, {});
        if (onStep) onStep(text);
    }
}

std::size_t lengthOf(const Value& v) {
    return v.isArray() ? v.asArray().size() : std::size_t(-1);
}

}  // namespace

TEST("store: ends with the batch-parse state: full values, no half-typed names") {
    Store store;
    streamInto(store);
    const auto batch = Parser(emptySchema(), "Col").parse(PROGRAM);
    CHECK_EQ(S(store.snapshot()), S(makeObject(batch->stateDeclarations)));
    CHECK_EQ(lengthOf(store.get("$ingredients")), std::size_t(11));
    const Value snap = store.snapshot();
    auto keys = snap.asObject().keys();
    std::sort(keys.begin(), keys.end());
    CHECK(keys == (std::vector<std::string>{"$checked", "$dishes", "$ingredients"}));
}

TEST("store: keeps a value the user set mid-stream") {
    Store store;
    streamInto(store, [&](const std::string& text) {
        const Value checked = store.get("$checked");
        const bool empty = !checked.isArray() || checked.asArray().empty();
        if (text.find("$checked = []\n") != std::string::npos && empty) store.set("$checked", J(R"(["2 limes"])"));
    });
    CHECK_EQ(S(store.get("$checked")), N(R"(["2 limes"])"));
    CHECK_EQ(lengthOf(store.get("$ingredients")), std::size_t(11));
}

TEST("store: declares a $name that ends the program (trailing %j)") {
    for (const char* end : {"", "\n"}) {
        const std::string src = std::string("root = Col([Input(email)])\nemail = $email") + end;
        StreamParser sp(emptySchema(), "Col");
        Store store;
        for (std::size_t i = 5; i < src.size(); i += 5)
            store.initialize(sp.set(src.substr(0, i))->stateDeclarations, {});
        store.initialize(sp.set(src, true)->stateDeclarations, {});
        const Value batch = makeObject(Parser(emptySchema(), "Col").parse(src)->stateDeclarations);
        CHECK_EQ(S(batch), N(R"({"$email": null})"));
        CHECK_EQ(S(store.snapshot()), S(batch));
    }
}

TEST("store: a value restored with pristine: true (@Reset) can still be replaced") {
    Store store;
    store.initialize(J(R"({"$title": "Quarterly rev"})").asObject(), {});
    store.set("$title", "user edit");
    store.set("$title", "Quarterly rev", true);
    store.initialize(J(R"({"$title": "Quarterly revenue"})").asObject(), {});
    CHECK_EQ(S(store.get("$title")), N(R"("Quarterly revenue")"));
}
