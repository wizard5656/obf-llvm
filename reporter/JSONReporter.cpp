// ═══════════════════════════════════════════════════════════════
// JSONReporter.cpp — JSON Report Generator
// ═══════════════════════════════════════════════════════════════
// Purpose: Generate comprehensive JSON obfuscation report
//          containing all statistics from ReportCollector
// LLVM API Version: 16+
// ═══════════════════════════════════════════════════════════════

#include "../passes/ReportCollector.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <ctime>

namespace obf {

class JSONReporter {
public:
    static std::string generate(
        const std::string &inputFile,
        const std::string &outputFile,
        const std::string &inputHash,
        const std::string &outputHash,
        int64_t inputSize,
        int64_t outputSize,
        const std::string &platform,
        const std::string &arch,
        int level,
        int cycles,
        unsigned seed,
        const std::string &llvmVersion,
        const std::map<std::string, std::string> &cliFlags) {

        auto &RC = ReportCollector::getInstance();
        auto counters = RC.getAllCounters();
        auto lists = RC.getAllLists();
        auto nested = RC.getAllNested();

        std::ostringstream json;
        json << "{\n";

        // Section 1: Run Configuration
        json << "  \"run_configuration\": {\n";
        json << "    \"timestamp\": \"" << getISO8601() << "\",\n";
        json << "    \"tool_version\": \"1.0.0\",\n";
        json << "    \"input_file\": \"" << escapeJSON(inputFile) << "\",\n";
        json << "    \"input_hash_sha256\": \"" << inputHash << "\",\n";
        json << "    \"input_size_bytes\": " << inputSize << ",\n";
        json << "    \"output_file\": \"" << escapeJSON(outputFile) << "\",\n";
        json << "    \"output_hash_sha256\": \"" << outputHash << "\",\n";
        json << "    \"output_size_bytes\": " << outputSize << ",\n";
        json << "    \"platform\": \"" << platform << "\",\n";
        json << "    \"architecture\": \"" << arch << "\",\n";
        json << "    \"obfuscation_level\": " << level << ",\n";
        json << "    \"cycles_requested\": " << cycles << ",\n";
        json << "    \"random_seed\": " << seed << ",\n";
        json << "    \"llvm_version\": \"" << llvmVersion << "\",\n";
        json << "    \"cli_flags\": {\n";
        int flagIdx = 0;
        for (const auto &[k, v] : cliFlags) {
            json << "      \"" << escapeJSON(k) << "\": \""
                 << escapeJSON(v) << "\"";
            if (++flagIdx < (int)cliFlags.size()) json << ",";
            json << "\n";
        }
        json << "    }\n";
        json << "  },\n";

        // Section 2: Output Attributes
        json << "  \"output_attributes\": {\n";
        int64_t sizeDelta = outputSize - inputSize;
        double sizePct = (inputSize > 0) ?
            (double)sizeDelta / inputSize * 100.0 : 0.0;
        json << "    \"size_delta_bytes\": " << sizeDelta << ",\n";
        json << "    \"size_delta_percent\": " << std::fixed
             << std::setprecision(2) << sizePct << ",\n";
        json << "    \"binary_format\": \""
             << (platform == "win" ? "PE32+" : "ELF64") << "\"\n";
        json << "  },\n";

        // Section 3: Obfuscation Statistics
        json << "  \"obfuscation_statistics\": {\n";

        // Control Flow
        json << "    \"control_flow\": {\n";
        json << "      \"bcf_bogus_branches\": " << getC(counters, "bcf.bogus_branches_inserted") << ",\n";
        json << "      \"bcf_opaque_predicates\": " << getC(counters, "bcf.opaque_predicates_used") << ",\n";
        json << "      \"cff_functions_flattened\": " << getC(counters, "cff.functions_flattened") << ",\n";
        json << "      \"cff_bbs_as_states\": " << getC(counters, "cff.bbs_converted_to_states") << ",\n";
        json << "      \"dead_code_functions\": " << getC(counters, "dead_code.fake_functions_injected") << ",\n";
        json << "      \"func_split_count\": " << getC(counters, "func_split.functions_split") << "\n";
        json << "    },\n";

        // Instruction Level
        json << "    \"instruction_level\": {\n";
        json << "      \"total_substitutions\": " << getC(counters, "insn_sub.total_substitutions") << ",\n";
        json << "      \"mba_transforms\": " << getC(counters, "insn_sub.mba_transforms") << ",\n";
        json << "      \"add_substitutions\": " << getC(counters, "insn_sub.add_substitutions") << ",\n";
        json << "      \"sub_substitutions\": " << getC(counters, "insn_sub.sub_substitutions") << ",\n";
        json << "      \"xor_substitutions\": " << getC(counters, "insn_sub.xor_substitutions") << ",\n";
        json << "      \"junk_instructions\": " << getC(counters, "bcf.junk_instructions_inserted") << "\n";
        json << "    },\n";

        // String Obfuscation
        json << "    \"string_obfuscation\": {\n";
        json << "      \"total_strings_found\": " << getC(counters, "str_enc.total_strings_found") << ",\n";
        json << "      \"xor_encrypted\": " << getC(counters, "str_enc.xor_encrypted") << ",\n";
        json << "      \"aes_encrypted\": " << getC(counters, "str_enc.aes_encrypted") << ",\n";
        json << "      \"split_count\": " << getC(counters, "str_enc.split_count") << ",\n";
        json << "      \"stack_constructed\": " << getC(counters, "str_enc.stack_constructed") << ",\n";
        json << "      \"total_operations\": " << getC(counters, "str_enc.total_operations") << "\n";
        json << "    },\n";

        // Data Obfuscation
        json << "    \"data_obfuscation\": {\n";
        json << "      \"globals_split\": " << getC(counters, "data_obf.globals_split") << ",\n";
        json << "      \"constants_unfolded\": " << getC(counters, "data_obf.constants_unfolded") << "\n";
        json << "    },\n";

        // Anti-Reversing
        json << "    \"anti_reversing\": {\n";
        json << "      \"anti_debug_checks\": " << getC(counters, "anti_debug.total_checks") << ",\n";
        json << "      \"anti_vm_checks\": " << getC(counters, "anti_vm.total_checks") << ",\n";
        json << "      \"timing_checks\": " << getC(counters, "anti_debug.timing_checks") << ",\n";
        json << "      \"patch_detection_checks\": " << getC(counters, "patch_detect.crc_checks") << "\n";
        json << "    },\n";

        // Virtualization
        json << "    \"virtualization\": {\n";
        json << "      \"functions_virtualized\": " << getC(counters, "virt.functions_virtualized") << ",\n";
        json << "      \"total_bytecode_insns\": " << getC(counters, "virt.total_bytecode_insns") << ",\n";
        json << "      \"interpreter_stub_size\": " << getC(counters, "virt.interpreter_stub_size") << "\n";
        json << "    }\n";
        json << "  },\n";

        // Section 4: Complexity Metrics (placeholder computed by CLI)
        json << "  \"complexity_metrics\": {\n";
        json << "    \"code_size_inflation\": " << std::fixed
             << std::setprecision(2)
             << ((inputSize > 0) ? (double)outputSize / inputSize : 1.0) << "\n";
        json << "  },\n";

        // Section 5: Resistance Score
        int score = computeResistanceScore(counters);
        json << "  \"resistance_score\": {\n";
        json << "    \"score\": " << score << ",\n";
        json << "    \"grade\": \"" << getGrade(score) << "\",\n";
        json << "    \"justification\": \"" << getJustification(score) << "\"\n";
        json << "  },\n";

        // Section 6: Warnings
        json << "  \"warnings\": []\n";

        json << "}\n";

        return json.str();
    }

    static void writeToFile(const std::string &content,
                             const std::string &path) {
        std::ofstream file(path);
        file << content;
        file.close();
    }

private:
    static int64_t getC(const std::map<std::string, int64_t> &c,
                         const std::string &key) {
        auto it = c.find(key);
        return (it != c.end()) ? it->second : 0;
    }

    static std::string escapeJSON(const std::string &s) {
        std::string result;
        for (char c : s) {
            switch (c) {
            case '"':  result += "\\\""; break;
            case '\\': result += "\\\\"; break;
            case '\n': result += "\\n";  break;
            case '\t': result += "\\t";  break;
            default:   result += c;
            }
        }
        return result;
    }

    static std::string getISO8601() {
        time_t now = time(nullptr);
        struct tm *t = gmtime(&now);
        char buf[64];
        strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", t);
        return std::string(buf);
    }

    static int computeResistanceScore(
        const std::map<std::string, int64_t> &c) {
        int score = 0;

        // Control flow (max 25 points)
        if (getC(c, "bcf.bogus_branches_inserted") > 0) score += 8;
        if (getC(c, "cff.functions_flattened") > 0) score += 10;
        if (getC(c, "dead_code.fake_functions_injected") > 0) score += 4;
        if (getC(c, "func_split.functions_split") > 0) score += 3;

        // Instruction substitution (max 15)
        if (getC(c, "insn_sub.total_substitutions") > 0) score += 8;
        if (getC(c, "insn_sub.mba_transforms") > 0) score += 7;

        // String encryption (max 10)
        if (getC(c, "str_enc.total_operations") > 0) score += 10;

        // Data obfuscation (max 5)
        if (getC(c, "data_obf.globals_split") > 0) score += 3;
        if (getC(c, "data_obf.constants_unfolded") > 0) score += 2;

        // Anti-reversing (max 20)
        if (getC(c, "anti_debug.total_checks") > 0) score += 8;
        if (getC(c, "anti_vm.total_checks") > 0) score += 6;
        if (getC(c, "patch_detect.crc_checks") > 0) score += 6;

        // Virtualization (max 25)
        if (getC(c, "virt.functions_virtualized") > 0) score += 25;

        return std::min(score, 100);
    }

    static std::string getGrade(int score) {
        if (score >= 95) return "A+";
        if (score >= 85) return "A";
        if (score >= 70) return "B";
        if (score >= 50) return "C";
        return "D";
    }

    static std::string getJustification(int score) {
        if (score >= 95) return "Maximum protection with all passes including virtualization.";
        if (score >= 85) return "Strong protection with comprehensive pass coverage.";
        if (score >= 70) return "Good protection. Consider adding virtualization for critical functions.";
        if (score >= 50) return "Moderate protection. Add anti-reversing and more passes for better coverage.";
        return "Light protection. Increase obfuscation level for production use.";
    }
};

} // namespace obf
