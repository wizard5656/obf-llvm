// ═══════════════════════════════════════════════════════════════
// HTMLReporter.cpp — Self-Contained HTML Report Generator
// ═══════════════════════════════════════════════════════════════
// Purpose: Generate a beautiful self-contained HTML obfuscation
//          report with inline SVG charts, no external CDN deps
// ═══════════════════════════════════════════════════════════════

#include "../passes/ReportCollector.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <algorithm>

namespace obf {

class HTMLReporter {
public:
    static void generate(const std::string &outputPath,
                          const std::string &jsonContent,
                          const std::map<std::string, int64_t> &counters,
                          int resistanceScore,
                          const std::string &grade) {
        std::ofstream out(outputPath);
        out << generateHTML(jsonContent, counters,
                            resistanceScore, grade);
        out.close();
    }

private:
    static std::string generateHTML(
        const std::string &jsonContent,
        const std::map<std::string, int64_t> &counters,
        int score, const std::string &grade) {

        std::ostringstream html;
        html << R"(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>OBF-LLVM Obfuscation Report</title>
<style>
:root {
    --bg-primary: #0d1117;
    --bg-secondary: #161b22;
    --bg-tertiary: #21262d;
    --text-primary: #e6edf3;
    --text-secondary: #8b949e;
    --accent-blue: #58a6ff;
    --accent-green: #3fb950;
    --accent-orange: #d29922;
    --accent-red: #f85149;
    --accent-purple: #bc8cff;
    --border: #30363d;
    --gradient-1: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
    --gradient-2: linear-gradient(135deg, #f093fb 0%, #f5576c 100%);
}
* { margin: 0; padding: 0; box-sizing: border-box; }
body {
    font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif;
    background: var(--bg-primary);
    color: var(--text-primary);
    line-height: 1.6;
    padding: 2rem;
}
.container { max-width: 1200px; margin: 0 auto; }
h1 {
    font-size: 2.5rem;
    background: var(--gradient-1);
    -webkit-background-clip: text;
    -webkit-text-fill-color: transparent;
    margin-bottom: 0.5rem;
}
.subtitle { color: var(--text-secondary); margin-bottom: 2rem; font-size: 1.1rem; }
.section {
    background: var(--bg-secondary);
    border: 1px solid var(--border);
    border-radius: 12px;
    padding: 1.5rem;
    margin-bottom: 1.5rem;
}
.section-header {
    display: flex;
    justify-content: space-between;
    align-items: center;
    cursor: pointer;
    user-select: none;
}
.section-header h2 {
    font-size: 1.3rem;
    color: var(--accent-blue);
}
.section-header .toggle {
    font-size: 1.5rem;
    color: var(--text-secondary);
    transition: transform 0.3s;
}
.section-content { margin-top: 1rem; }
.section.collapsed .section-content { display: none; }
.section.collapsed .toggle { transform: rotate(-90deg); }
.stat-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
    gap: 1rem;
}
.stat-card {
    background: var(--bg-tertiary);
    border-radius: 8px;
    padding: 1rem;
    text-align: center;
}
.stat-value {
    font-size: 2rem;
    font-weight: bold;
    color: var(--accent-green);
}
.stat-label {
    color: var(--text-secondary);
    font-size: 0.85rem;
    margin-top: 0.25rem;
}
.score-gauge {
    display: flex;
    align-items: center;
    justify-content: center;
    gap: 2rem;
    padding: 2rem;
}
.gauge-circle {
    position: relative;
    width: 200px;
    height: 200px;
}
.grade-display {
    text-align: center;
}
.grade-letter {
    font-size: 4rem;
    font-weight: bold;
}
.grade-label { color: var(--text-secondary); }
.bar-chart { margin: 1rem 0; }
.bar-row {
    display: flex;
    align-items: center;
    margin: 0.5rem 0;
}
.bar-label {
    width: 200px;
    font-size: 0.85rem;
    color: var(--text-secondary);
}
.bar-container {
    flex: 1;
    background: var(--bg-tertiary);
    border-radius: 4px;
    height: 24px;
    overflow: hidden;
}
.bar-fill {
    height: 100%;
    border-radius: 4px;
    transition: width 0.5s ease;
    display: flex;
    align-items: center;
    padding-left: 8px;
    font-size: 0.75rem;
    font-weight: bold;
}
.json-block {
    background: var(--bg-tertiary);
    border-radius: 8px;
    padding: 1rem;
    overflow-x: auto;
    font-family: 'Fira Code', 'Cascadia Code', monospace;
    font-size: 0.85rem;
    line-height: 1.8;
    max-height: 600px;
    overflow-y: auto;
}
.json-key { color: var(--accent-blue); }
.json-string { color: var(--accent-green); }
.json-number { color: var(--accent-orange); }
.json-bool { color: var(--accent-purple); }
footer {
    text-align: center;
    color: var(--text-secondary);
    padding: 2rem 0;
    font-size: 0.85rem;
}
</style>
</head>
<body>
<div class="container">
<h1>&#x1F6E1; OBF-LLVM Report</h1>
<p class="subtitle">Advanced Object File Obfuscation Analysis</p>
)";

        // Resistance Score Section
        html << "<div class=\"section\">\n";
        html << "<div class=\"section-header\" onclick=\"toggleSection(this)\">\n";
        html << "<h2>&#x1F3AF; Resistance Score</h2>\n";
        html << "<span class=\"toggle\">&#x25BC;</span>\n";
        html << "</div>\n<div class=\"section-content\">\n";
        html << "<div class=\"score-gauge\">\n";

        // SVG Gauge
        html << generateSVGGauge(score);

        // Grade display
        std::string gradeColor = "#3fb950";
        if (score < 50) gradeColor = "#f85149";
        else if (score < 70) gradeColor = "#d29922";
        else if (score < 85) gradeColor = "#58a6ff";

        html << "<div class=\"grade-display\">\n";
        html << "<div class=\"grade-letter\" style=\"color: " << gradeColor << "\">"
             << grade << "</div>\n";
        html << "<div class=\"grade-label\">Protection Grade</div>\n";
        html << "</div>\n";
        html << "</div>\n</div>\n</div>\n\n";

        // Statistics Sections
        html << generateStatSection("&#x1F500; Control Flow",
            {{"BCF Branches", getC(counters, "bcf.bogus_branches_inserted")},
             {"Opaque Predicates", getC(counters, "bcf.opaque_predicates_used")},
             {"Functions Flattened", getC(counters, "cff.functions_flattened")},
             {"Dead Functions", getC(counters, "dead_code.fake_functions_injected")},
             {"Functions Split", getC(counters, "func_split.functions_split")}});

        html << generateStatSection("&#x2699; Instruction Level",
            {{"Total Substitutions", getC(counters, "insn_sub.total_substitutions")},
             {"MBA Transforms", getC(counters, "insn_sub.mba_transforms")},
             {"ADD Subs", getC(counters, "insn_sub.add_substitutions")},
             {"SUB Subs", getC(counters, "insn_sub.sub_substitutions")},
             {"XOR Subs", getC(counters, "insn_sub.xor_substitutions")}});

        html << generateStatSection("&#x1F512; String Encryption",
            {{"Total Found", getC(counters, "str_enc.total_strings_found")},
             {"XOR Encrypted", getC(counters, "str_enc.xor_encrypted")},
             {"AES Encrypted", getC(counters, "str_enc.aes_encrypted")},
             {"Split", getC(counters, "str_enc.split_count")},
             {"Stack Constructed", getC(counters, "str_enc.stack_constructed")},
             {"Total Operations", getC(counters, "str_enc.total_operations")}});

        html << generateStatSection("&#x1F6E1; Anti-Reversing",
            {{"Anti-Debug Checks", getC(counters, "anti_debug.total_checks")},
             {"Anti-VM Checks", getC(counters, "anti_vm.total_checks")},
             {"Timing Checks", getC(counters, "anti_debug.timing_checks")},
             {"Patch Detection", getC(counters, "patch_detect.crc_checks")}});

        html << generateStatSection("&#x1F4BB; Virtualization",
            {{"Functions Virtualized", getC(counters, "virt.functions_virtualized")},
             {"Bytecode Instructions", getC(counters, "virt.total_bytecode_insns")},
             {"Interpreter Size", getC(counters, "virt.interpreter_stub_size")}});

        // Bar Chart
        html << generateBarChartSection(counters);

        // JSON Config Block
        html << "<div class=\"section\">\n";
        html << "<div class=\"section-header\" onclick=\"toggleSection(this)\">\n";
        html << "<h2>&#x1F4CB; Full Report (JSON)</h2>\n";
        html << "<span class=\"toggle\">&#x25BC;</span>\n";
        html << "</div>\n<div class=\"section-content\">\n";
        html << "<div class=\"json-block\">" << syntaxHighlightJSON(jsonContent) << "</div>\n";
        html << "</div>\n</div>\n\n";

        // Footer
        html << "<footer>\n";
        html << "Generated by OBF-LLVM v1.0.0 | "
             << getTimestamp() << "\n";
        html << "</footer>\n</div>\n\n";

        // JavaScript for collapsible sections
        html << R"(<script>
function toggleSection(header) {
    header.parentElement.classList.toggle('collapsed');
}
</script>
</body>
</html>)";

        return html.str();
    }

    static int64_t getC(const std::map<std::string, int64_t> &c,
                         const std::string &k) {
        auto it = c.find(k);
        return (it != c.end()) ? it->second : 0;
    }

    static std::string generateSVGGauge(int score) {
        std::ostringstream svg;
        int radius = 80;
        int circumference = static_cast<int>(2 * 3.14159 * radius);
        int dashOffset = circumference - (circumference * score / 100);

        std::string color = "#3fb950";
        if (score < 50) color = "#f85149";
        else if (score < 70) color = "#d29922";
        else if (score < 85) color = "#58a6ff";

        svg << "<svg width=\"200\" height=\"200\" class=\"gauge-circle\">\n";
        svg << "  <circle cx=\"100\" cy=\"100\" r=\"" << radius
            << "\" fill=\"none\" stroke=\"#21262d\" stroke-width=\"12\"/>\n";
        svg << "  <circle cx=\"100\" cy=\"100\" r=\"" << radius
            << "\" fill=\"none\" stroke=\"" << color
            << "\" stroke-width=\"12\" stroke-linecap=\"round\" "
            << "stroke-dasharray=\"" << circumference
            << "\" stroke-dashoffset=\"" << dashOffset
            << "\" transform=\"rotate(-90 100 100)\"/>\n";
        svg << "  <text x=\"100\" y=\"105\" text-anchor=\"middle\" "
            << "font-size=\"36\" font-weight=\"bold\" fill=\""
            << color << "\">" << score << "</text>\n";
        svg << "  <text x=\"100\" y=\"130\" text-anchor=\"middle\" "
            << "font-size=\"12\" fill=\"#8b949e\">/100</text>\n";
        svg << "</svg>\n";
        return svg.str();
    }

    static std::string generateStatSection(
        const std::string &title,
        const std::vector<std::pair<std::string, int64_t>> &stats) {
        std::ostringstream html;
        html << "<div class=\"section\">\n";
        html << "<div class=\"section-header\" onclick=\"toggleSection(this)\">\n";
        html << "<h2>" << title << "</h2>\n";
        html << "<span class=\"toggle\">&#x25BC;</span>\n";
        html << "</div>\n<div class=\"section-content\">\n";
        html << "<div class=\"stat-grid\">\n";
        for (const auto &[label, value] : stats) {
            html << "<div class=\"stat-card\">\n";
            html << "  <div class=\"stat-value\">" << value << "</div>\n";
            html << "  <div class=\"stat-label\">" << label << "</div>\n";
            html << "</div>\n";
        }
        html << "</div>\n</div>\n</div>\n\n";
        return html.str();
    }

    static std::string generateBarChartSection(
        const std::map<std::string, int64_t> &counters) {
        std::ostringstream html;
        html << "<div class=\"section\">\n";
        html << "<div class=\"section-header\" onclick=\"toggleSection(this)\">\n";
        html << "<h2>&#x1F4CA; Obfuscation Coverage</h2>\n";
        html << "<span class=\"toggle\">&#x25BC;</span>\n";
        html << "</div>\n<div class=\"section-content\">\n";
        html << "<div class=\"bar-chart\">\n";

        struct BarData { std::string label; int64_t value; std::string color; };
        std::vector<BarData> bars = {
            {"Control Flow", getC(counters, "bcf.bogus_branches_inserted") +
                              getC(counters, "cff.functions_flattened"), "#58a6ff"},
            {"Instruction Sub", getC(counters, "insn_sub.total_substitutions"), "#3fb950"},
            {"String Encryption", getC(counters, "str_enc.total_operations"), "#d29922"},
            {"Anti-Reversing", getC(counters, "anti_debug.total_checks") +
                                getC(counters, "anti_vm.total_checks"), "#f85149"},
            {"Virtualization", getC(counters, "virt.functions_virtualized"), "#bc8cff"},
            {"Dead Code", getC(counters, "dead_code.fake_functions_injected"), "#f0883e"}
        };

        int64_t maxVal = 1;
        for (const auto &b : bars) maxVal = std::max(maxVal, b.value);

        for (const auto &b : bars) {
            int pct = (maxVal > 0) ? static_cast<int>(b.value * 100 / maxVal) : 0;
            pct = std::max(pct, 2); // Minimum visible width
            html << "<div class=\"bar-row\">\n";
            html << "  <div class=\"bar-label\">" << b.label << "</div>\n";
            html << "  <div class=\"bar-container\">\n";
            html << "    <div class=\"bar-fill\" style=\"width:" << pct
                 << "%;background:" << b.color << "\">" << b.value << "</div>\n";
            html << "  </div>\n</div>\n";
        }

        html << "</div>\n</div>\n</div>\n\n";
        return html.str();
    }

    static std::string syntaxHighlightJSON(const std::string &json) {
        std::ostringstream out;
        bool inString = false;
        bool isKey = false;
        bool escaped = false;

        for (size_t i = 0; i < json.size(); i++) {
            char c = json[i];

            if (escaped) {
                out << c;
                escaped = false;
                continue;
            }

            if (c == '\\') {
                out << c;
                escaped = true;
                continue;
            }

            if (c == '"') {
                if (!inString) {
                    inString = true;
                    // Determine if key or value
                    isKey = false;
                    for (size_t j = i + 1; j < json.size(); j++) {
                        if (json[j] == '"') {
                            // Check if followed by :
                            for (size_t k = j + 1; k < json.size(); k++) {
                                if (json[k] == ':') { isKey = true; break; }
                                if (json[k] != ' ') break;
                            }
                            break;
                        }
                    }
                    out << "<span class=\""
                        << (isKey ? "json-key" : "json-string") << "\">";
                    out << c;
                } else {
                    out << c;
                    out << "</span>";
                    inString = false;
                }
            } else if (!inString && (c >= '0' && c <= '9' || c == '-' || c == '.')) {
                out << "<span class=\"json-number\">" << c;
                while (i + 1 < json.size() &&
                       (json[i+1] >= '0' && json[i+1] <= '9' ||
                        json[i+1] == '.' || json[i+1] == 'e' ||
                        json[i+1] == '-' || json[i+1] == '+')) {
                    out << json[++i];
                }
                out << "</span>";
            } else if (!inString && c == '\n') {
                out << "<br>";
            } else if (!inString && c == ' ') {
                out << "&nbsp;";
            } else {
                out << c;
            }
        }
        return out.str();
    }

    static std::string getTimestamp() {
        time_t now = time(nullptr);
        struct tm *t = localtime(&now);
        char buf[64];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", t);
        return std::string(buf);
    }
};

} // namespace obf
