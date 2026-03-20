/* ═══════════════════════════════════════════════════════════════
 * string_decrypt.c — Runtime String Decryption Stubs
 * ═══════════════════════════════════════════════════════════════
 * Purpose: Runtime XOR and AES decryption functions linked into
 *          the obfuscated binary for string decryption at runtime
 * Algorithm: XOR decrypt with key rotation, simplified AES decrypt
 * ═══════════════════════════════════════════════════════════════ */

#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* ── XOR Decryption ─────────────────────────────────────────── */

void obf_xor_decrypt(uint8_t *data, const uint8_t *key,
                      size_t data_len, size_t key_len) {
    for (size_t i = 0; i < data_len; i++) {
        data[i] ^= key[i % key_len];
    }
}

void obf_xor_decrypt_inplace(uint8_t *data, size_t data_len,
                               uint8_t seed) {
    uint8_t key = seed;
    for (size_t i = 0; i < data_len; i++) {
        data[i] ^= key;
        key = (uint8_t)((key * 31 + 17) & 0xFF);
    }
}

/* ── Simplified AES-like Decryption (10-round XOR+rotation) ── */

void obf_aes_decrypt(uint8_t *data, size_t data_len,
                      const uint8_t key[16]) {
    /* Reverse 10 rounds of XOR + rotation */
    for (int round = 9; round >= 0; round--) {
        for (size_t i = 0; i < data_len; i++) {
            /* Reverse round constant XOR */
            data[i] ^= (uint8_t)(round * 37 + i * 13);
            /* Reverse ROL 3 → ROR 3 */
            data[i] = (uint8_t)((data[i] >> 3) | (data[i] << 5));
            /* Reverse key XOR */
            data[i] ^= key[i % 16];
        }
    }
}

/* ── String Reassembly Helper ─────────────────────────────── */

void obf_reassemble_string(uint8_t *dest, const uint8_t **fragments,
                             const size_t *frag_lengths,
                             size_t num_fragments) {
    size_t offset = 0;
    for (size_t f = 0; f < num_fragments; f++) {
        memcpy(dest + offset, fragments[f], frag_lengths[f]);
        offset += frag_lengths[f];
    }
}

/* ── Stack String Construction Helper ─────────────────────── */

void obf_construct_string_on_stack(uint8_t *dest,
                                     const uint8_t *obfuscated,
                                     const uint8_t *xor_mask,
                                     size_t length) {
    for (size_t i = 0; i < length; i++) {
        dest[i] = obfuscated[i] ^ xor_mask[i];
    }
}
