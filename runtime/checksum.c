/* ═══════════════════════════════════════════════════════════════
 * checksum.c — Runtime CRC32 Self-Integrity Check
 * ═══════════════════════════════════════════════════════════════
 * Purpose: Compute CRC32 checksum of code sections at runtime
 *          for binary tampering / patching detection
 * Algorithm: Standard CRC32 with polynomial 0xEDB88320
 * ═══════════════════════════════════════════════════════════════ */

#include <stdint.h>
#include <stddef.h>

/* ── CRC32 Lookup Table ─────────────────────────────────────── */
static uint32_t crc32_table[256];
static int table_initialized = 0;

static void init_crc32_table(void) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t crc = i;
        for (int j = 0; j < 8; j++) {
            if (crc & 1)
                crc = (crc >> 1) ^ 0xEDB88320u;
            else
                crc >>= 1;
        }
        crc32_table[i] = crc;
    }
    table_initialized = 1;
}

/* ── Compute CRC32 ──────────────────────────────────────────── */
uint32_t obf_crc32(const uint8_t *data, size_t length) {
    if (!table_initialized) init_crc32_table();

    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < length; i++) {
        uint8_t index = (uint8_t)((crc ^ data[i]) & 0xFF);
        crc = (crc >> 8) ^ crc32_table[index];
    }
    return crc ^ 0xFFFFFFFFu;
}

/* ── Section Verification ───────────────────────────────────── */

static uint32_t expected_checksum = 0;
static const uint8_t *section_start = 0;
static size_t section_length = 0;

void obf_checksum_init(const uint8_t *start, size_t length) {
    section_start = start;
    section_length = length;
    expected_checksum = obf_crc32(start, length);
}

int obf_checksum_verify(void) {
    if (section_start == 0 || section_length == 0) return 0;

    uint32_t current = obf_crc32(section_start, section_length);
    return (current == expected_checksum) ? 0 : 1; /* 1 = tampered */
}
