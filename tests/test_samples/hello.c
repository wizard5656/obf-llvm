/* ═══════════════════════════════════════════════════════════════
 * hello.c — Basic Test Program
 * Purpose: Minimal C program to test obfuscation pipeline
 * ═══════════════════════════════════════════════════════════════ */

#include <stdio.h>
#include <string.h>

const char *secret_message = "Hello from OBF-LLVM!";
const char *api_key = "sk-1234567890abcdef";

int add(int a, int b) {
    return a + b;
}

int subtract(int a, int b) {
    return a - b;
}

int multiply(int a, int b) {
    return a * b;
}

int compute(int x) {
    int result = 0;
    for (int i = 0; i < x; i++) {
        result += (i * 3) ^ (i + 7);
        if (result > 1000) {
            result = result % 500;
        }
    }
    return result;
}

int main(int argc, char *argv[]) {
    printf("%s\n", secret_message);
    printf("API Key: %s\n", api_key);

    int a = 42, b = 17;
    printf("add(%d, %d) = %d\n", a, b, add(a, b));
    printf("subtract(%d, %d) = %d\n", a, b, subtract(a, b));
    printf("multiply(%d, %d) = %d\n", a, b, multiply(a, b));
    printf("compute(%d) = %d\n", a, compute(a));

    return 0;
}
