// ═══════════════════════════════════════════════════════════════
// ReportCollector.h — Thread-Safe Statistics Aggregation Singleton
// ═══════════════════════════════════════════════════════════════
// Purpose: Central collection point for obfuscation statistics
//          from all LLVM passes. Thread-safe via mutex.
// LLVM API Version: 16+
// Technique: Singleton pattern with mutex-guarded maps
// ═══════════════════════════════════════════════════════════════

#ifndef OBF_LLVM_REPORT_COLLECTOR_H
#define OBF_LLVM_REPORT_COLLECTOR_H

#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace obf {

/// Thread-safe singleton that aggregates obfuscation statistics
/// from all passes in the pipeline. Each pass calls increment(),
/// set(), or addToList() to record its actions.
class ReportCollector {
public:
    /// Get the global singleton instance
    static ReportCollector &getInstance();

    // ── Integer Counters ──────────────────────────────────
    /// Atomically increment a named counter by the given amount
    void increment(const std::string &key, int64_t amount = 1);
    /// Set a named counter to an exact value (overwrites)
    void set(const std::string &key, int64_t value);
    /// Retrieve a counter value (returns 0 if not set)
    int64_t get(const std::string &key) const;

    // ── String Lists ──────────────────────────────────────
    /// Append a string entry to a named list
    void addToList(const std::string &key, const std::string &entry);
    /// Retrieve all entries in a named list
    std::vector<std::string> getList(const std::string &key) const;

    // ── Sub-maps (for per-function or per-cycle stats) ───
    /// Set a value in a namespaced sub-map: category.subkey = value
    void setNested(const std::string &category,
                   const std::string &subkey, int64_t value);
    /// Get a value from a namespaced sub-map
    int64_t getNested(const std::string &category,
                      const std::string &subkey) const;

    // ── Bulk Access ──────────────────────────────────────
    /// Get all integer counters as a const reference (caller must
    /// not hold the reference across concurrent modifications)
    std::map<std::string, int64_t> getAllCounters() const;
    /// Get all string lists
    std::map<std::string, std::vector<std::string>> getAllLists() const;
    /// Get all nested maps
    std::map<std::string, std::map<std::string, int64_t>> getAllNested() const;

    // ── Utility ──────────────────────────────────────────
    /// Reset all collected statistics
    void reset();
    /// Dump all stats to stderr (for debugging)
    void dump() const;

    // Non-copyable, non-movable
    ReportCollector(const ReportCollector &) = delete;
    ReportCollector &operator=(const ReportCollector &) = delete;

private:
    ReportCollector() = default;

    mutable std::mutex Mutex;
    std::map<std::string, int64_t> Counters;
    std::map<std::string, std::vector<std::string>> Lists;
    std::map<std::string, std::map<std::string, int64_t>> Nested;
};

} // namespace obf

#endif // OBF_LLVM_REPORT_COLLECTOR_H
