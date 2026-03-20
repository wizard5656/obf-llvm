/* ═══════════════════════════════════════════════════════════════
 * crypto_sample.cpp — Crypto Test Program
 * Purpose: Test string encryption on crypto-related strings
 *          and test instruction substitution on crypto arithmetic
 * ═══════════════════════════════════════════════════════════════ */

#include <cstdio>
#include <cstdint>
#include <cstring>

// Sensitive strings that should be encrypted
const char *DB_PASSWORD = "super_secret_password_2024!";
const char *ENCRYPTION_KEY = "AES256-KEY-0xDEADBEEF";
const char *API_ENDPOINT = "https://api.secret-server.com/v2/auth";

// Simple XOR cipher (the kind of thing we want to protect)
void xor_cipher(uint8_t *data, size_t len, uint8_t key) {
    for (size_t i = 0; i < len; i++) {
        data[i] ^= key;
        data[i] = (uint8_t)((data[i] + 0x37) & 0xFF);
        data[i] ^= (uint8_t)(i & 0xFF);
    }
}

// Simple hash function
uint32_t simple_hash(const char *str) {
    uint32_t hash = 5381;
    int c;
    while ((c = *str++)) {
        hash = ((hash << 5) + hash) + c;
    }
    return hash;
}

// Key derivation (sensitive logic)
void derive_key(const char *password, uint8_t *key, size_t key_len) {
    uint32_t h = simple_hash(password);
    for (size_t i = 0; i < key_len; i++) {
        key[i] = (uint8_t)((h >> (i % 4 * 8)) & 0xFF);
        h = h * 1103515245 + 12345;
    }
}

bool verify_token(const char *token) {
    if (strlen(token) < 10) return false;
    uint32_t checksum = 0;
    for (size_t i = 0; i < strlen(token); i++) {
        checksum += (uint32_t)token[i] * (uint32_t)(i + 1);
        checksum ^= (checksum << 3);
    }
    return (checksum & 0xFFFF) == 0xA5A5;
}

int main() {
    printf("DB: %s\n", DB_PASSWORD);
    printf("Key: %s\n", ENCRYPTION_KEY);
    printf("API: %s\n", API_ENDPOINT);

    uint8_t data[] = "Test encryption data";
    xor_cipher(data, strlen((char*)data), 0x42);
    printf("Encrypted: ");
    for (size_t i = 0; i < sizeof(data) - 1; i++) {
        printf("%02x", data[i]);
    }
    printf("\n");

    uint8_t derived[16];
    derive_key(DB_PASSWORD, derived, 16);
    printf("Derived key: ");
    for (int i = 0; i < 16; i++) {
        printf("%02x", derived[i]);
    }
    printf("\n");

    printf("Hash of password: 0x%08x\n", simple_hash(DB_PASSWORD));

    return 0;
}
