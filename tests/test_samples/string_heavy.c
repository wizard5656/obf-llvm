/* ═══════════════════════════════════════════════════════════════
 * string_heavy.c — String-Heavy Test Program
 * Purpose: Test string encryption with many string literals
 * ═══════════════════════════════════════════════════════════════ */

#include <stdio.h>

const char *messages[] = {
    "Connection established to database server",
    "Authentication token: Bearer eyJhbGciOiJIUzI1NiJ9",
    "SELECT * FROM users WHERE admin=1",
    "INSERT INTO logs (action, timestamp) VALUES",
    "Error: Invalid credentials for user 'admin'",
    "Warning: SSL certificate verification disabled",
    "Configuration loaded from /etc/app/config.yml",
    "License key: XXXX-YYYY-ZZZZ-WWWW-1234",
    "API Secret: sk_live_abcdefghijklmnop",
    "Webhook URL: https://hooks.internal.corp/events",
};

const char *get_error_message(int code) {
    switch (code) {
        case 0: return "Success";
        case 1: return "Invalid username or password";
        case 2: return "Account locked - too many attempts";
        case 3: return "Session expired - please login again";
        case 4: return "Insufficient permissions for this action";
        case 5: return "Internal server error - contact admin";
        default: return "Unknown error occurred";
    }
}

void print_config(void) {
    printf("Server: %s\n", "prod-server-01.internal.corp");
    printf("Port: %s\n", "5432");
    printf("Database: %s\n", "production_db");
    printf("User: %s\n", "db_admin");
    printf("Password: %s\n", "P@ssw0rd!2024#Secure");
}

int main(void) {
    int num_messages = sizeof(messages) / sizeof(messages[0]);
    for (int i = 0; i < num_messages; i++) {
        printf("[%d] %s\n", i, messages[i]);
    }

    for (int i = 0; i <= 6; i++) {
        printf("Error %d: %s\n", i, get_error_message(i));
    }

    print_config();
    return 0;
}
