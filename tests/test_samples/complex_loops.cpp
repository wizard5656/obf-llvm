/* ═══════════════════════════════════════════════════════════════
 * complex_loops.cpp — Complex Control Flow Test Program
 * Purpose: Test BCF, CFF, and loop obfuscation with complex flow
 * ═══════════════════════════════════════════════════════════════ */

#include <cstdio>
#include <cstdlib>

int fibonacci(int n) {
    if (n <= 1) return n;
    int a = 0, b = 1;
    for (int i = 2; i <= n; i++) {
        int temp = a + b;
        a = b;
        b = temp;
    }
    return b;
}

int binary_search(int arr[], int size, int target) {
    int left = 0, right = size - 1;
    while (left <= right) {
        int mid = left + (right - left) / 2;
        if (arr[mid] == target) return mid;
        else if (arr[mid] < target) left = mid + 1;
        else right = mid - 1;
    }
    return -1;
}

void bubble_sort(int arr[], int n) {
    for (int i = 0; i < n - 1; i++) {
        int swapped = 0;
        for (int j = 0; j < n - i - 1; j++) {
            if (arr[j] > arr[j + 1]) {
                int temp = arr[j];
                arr[j] = arr[j + 1];
                arr[j + 1] = temp;
                swapped = 1;
            }
        }
        if (!swapped) break;
    }
}

int collatz_steps(int n) {
    int steps = 0;
    while (n != 1) {
        if (n % 2 == 0) {
            n /= 2;
        } else {
            n = 3 * n + 1;
        }
        steps++;
        if (steps > 10000) break; // Safety limit
    }
    return steps;
}

int nested_control_flow(int x, int y) {
    int result = 0;
    for (int i = 0; i < x; i++) {
        for (int j = 0; j < y; j++) {
            if (i % 2 == 0) {
                if (j % 3 == 0) {
                    result += i * j;
                } else if (j % 3 == 1) {
                    result -= i + j;
                } else {
                    result ^= (i << 2) | (j >> 1);
                }
            } else {
                switch (j % 4) {
                case 0: result += i; break;
                case 1: result *= 2; break;
                case 2: result -= j; break;
                case 3: result ^= i * j; break;
                }
            }
        }
        if (result > 100000) result %= 1000;
    }
    return result;
}

int main() {
    // Fibonacci
    for (int i = 0; i <= 20; i++) {
        printf("fib(%d) = %d\n", i, fibonacci(i));
    }

    // Sort and search
    int arr[] = {64, 34, 25, 12, 22, 11, 90, 45, 73, 5};
    int n = sizeof(arr) / sizeof(arr[0]);
    bubble_sort(arr, n);
    printf("Sorted: ");
    for (int i = 0; i < n; i++) printf("%d ", arr[i]);
    printf("\n");

    int idx = binary_search(arr, n, 25);
    printf("Found 25 at index: %d\n", idx);

    // Collatz
    printf("Collatz steps for 27: %d\n", collatz_steps(27));
    printf("Collatz steps for 871: %d\n", collatz_steps(871));

    // Nested control flow
    printf("Nested(10, 8) = %d\n", nested_control_flow(10, 8));

    return 0;
}
