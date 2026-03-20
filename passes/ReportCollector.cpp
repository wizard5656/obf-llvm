// ═══════════════════════════════════════════════════════════════
// ReportCollector.cpp — Thread-Safe Statistics Aggregation
// ═══════════════════════════════════════════════════════════════
// Purpose: Implementation of the ReportCollector singleton
// LLVM API Version: 16+
// ═══════════════════════════════════════════════════════════════

#include "ReportCollector.h"
#include <iostream>
#include <iomanip>

namespace obf {

ReportCollector &ReportCollector::getInstance() {
    static ReportCollector instance;
    return instance;
}

void ReportCollector::increment(const std::string &key, int64_t amount) {
    std::lock_guard<std::mutex> lock(Mutex);
    Counters[key] += amount;
}

void ReportCollector::set(const std::string &key, int64_t value) {
    std::lock_guard<std::mutex> lock(Mutex);
    Counters[key] = value;
}

int64_t ReportCollector::get(const std::string &key) const {
    std::lock_guard<std::mutex> lock(Mutex);
    auto it = Counters.find(key);
    return (it != Counters.end()) ? it->second : 0;
}

void ReportCollector::addToList(const std::string &key,
                                 const std::string &entry) {
    std::lock_guard<std::mutex> lock(Mutex);
    Lists[key].push_back(entry);
}

std::vector<std::string> ReportCollector::getList(
    const std::string &key) const {
    std::lock_guard<std::mutex> lock(Mutex);
    auto it = Lists.find(key);
    return (it != Lists.end()) ? it->second : std::vector<std::string>{};
}

void ReportCollector::setNested(const std::string &category,
                                 const std::string &subkey, int64_t value) {
    std::lock_guard<std::mutex> lock(Mutex);
    Nested[category][subkey] = value;
}

int64_t ReportCollector::getNested(const std::string &category,
                                    const std::string &subkey) const {
    std::lock_guard<std::mutex> lock(Mutex);
    auto catIt = Nested.find(category);
    if (catIt == Nested.end()) return 0;
    auto subIt = catIt->second.find(subkey);
    return (subIt != catIt->second.end()) ? subIt->second : 0;
}

std::map<std::string, int64_t> ReportCollector::getAllCounters() const {
    std::lock_guard<std::mutex> lock(Mutex);
    return Counters;
}

std::map<std::string, std::vector<std::string>>
ReportCollector::getAllLists() const {
    std::lock_guard<std::mutex> lock(Mutex);
    return Lists;
}

std::map<std::string, std::map<std::string, int64_t>>
ReportCollector::getAllNested() const {
    std::lock_guard<std::mutex> lock(Mutex);
    return Nested;
}

void ReportCollector::reset() {
    std::lock_guard<std::mutex> lock(Mutex);
    Counters.clear();
    Lists.clear();
    Nested.clear();
}

void ReportCollector::dump() const {
    std::lock_guard<std::mutex> lock(Mutex);

    std::cerr << "\n══════ OBF-LLVM Report Statistics ══════\n";

    std::cerr << "\n── Counters ──\n";
    for (const auto &[key, val] : Counters) {
        std::cerr << "  " << std::setw(45) << std::left << key
                  << " : " << val << "\n";
    }

    std::cerr << "\n── Lists ──\n";
    for (const auto &[key, vec] : Lists) {
        std::cerr << "  " << key << " (" << vec.size() << " entries):\n";
        for (const auto &entry : vec) {
            std::cerr << "    - " << entry << "\n";
        }
    }

    std::cerr << "\n── Nested Maps ──\n";
    for (const auto &[cat, submap] : Nested) {
        std::cerr << "  [" << cat << "]\n";
        for (const auto &[sub, val] : submap) {
            std::cerr << "    " << std::setw(40) << std::left << sub
                      << " : " << val << "\n";
        }
    }

    std::cerr << "════════════════════════════════════════\n\n";
}

} // namespace obf
