// SPDX-License-Identifier: MIT
// Benchmark inputs, shared with bench/lang-core.mjs: a small card, a medium dashboard and a large
// generated report (hundreds of statements).
#pragma once

#include <string>
#include <vector>

struct BenchProgram {
    std::string name;
    std::string text;
};

inline std::string largeReport(int sections) {
    std::string s = "root = Stack([title";
    for (int i = 0; i < sections; ++i) s += ", sec" + std::to_string(i);
    s += "])\ntitle = TextContent(\"Annual report\", \"large-heavy\")\n";
    for (int i = 0; i < sections; ++i) {
        const std::string n = std::to_string(i);
        s += "sec" + n + " = Card([h" + n + ", t" + n + ", c" + n + ", tbl" + n + "])\n";
        s += "h" + n + " = CardHeader(\"Section " + n + "\", \"Details for region " + n + "\")\n";
        s += "t" + n + " = TextContent(\"Revenue grew **" + std::to_string(i % 17) +
             "%** this quarter, driven by enterprise renewals.\")\n";
        s += "c" + n + " = BarChart([\"Q1\", \"Q2\", \"Q3\", \"Q4\"], [Series(\"Revenue\", [" +
             std::to_string(i % 7 + 1) + ", 4, 5, 7]), Series(\"Cost\", [2, 3, 3, 4])])\n";
        s += "tbl" + n + " = Table([Col(\"Metric\", [\"Users\", \"Churn\", \"NPS\"]), Col(\"Value\", [" +
             std::to_string(1000 + i) + ", 2.1, 54])])\n";
    }
    return s;
}

inline std::vector<BenchProgram> benchPrograms() {
    return {
        {"card (4 statements)",
         "root = Stack([card])\ncard = Card([CardHeader(\"Weather\", \"Lisbon\"), TextContent(\"Sunny, 21°C\"), "
         "tags])\n"
         "tags = TagBlock([\"sun\", \"breeze\"])\n"},
        {"dashboard (≈12 statements)",
         "root = Stack([header, kpis, chart, table])\nheader = CardHeader(\"Q3 revenue review\", \"From the "
         "warehouse\")\n"
         "kpis = OverviewCardBlock([k1, k2, k3])\nk1 = OverviewCardItem(\"rev\", Text(\"text\", \"Revenue\"), "
         "MetricIndicatorInline(\"$4.2M\"))\n"
         "k2 = OverviewCardItem(\"ord\", Text(\"text\", \"Orders\"), MetricIndicatorInline(\"18,240\"))\n"
         "k3 = OverviewCardItem(\"churn\", Text(\"text\", \"Churn\"), MetricIndicatorInline(\"2.1%\"))\n"
         "chart = BarChart([\"NA\", \"EU\", \"APAC\"], [Series(\"2025\", [1.2, 0.9, 0.7]), Series(\"2026\", [1.4, 1.1, "
         "1.2])])\n"
         "table = Table([Col(\"Region\", [\"NA\", \"EU\", \"APAC\"]), Col(\"Revenue\", [1.4, 1.1, 1.2])])\n"},
        {"report (≈500 statements)", largeReport(100)},
    };
}
