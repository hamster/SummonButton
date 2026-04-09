#pragma once
#include <Arduino.h>

// Result of a send-notification call
struct SendResult {
    bool    ok;
    String  receipt;  // non-empty only for priority=2 (emergency) messages
    String  errorMsg;
};

// Result of polling a receipt for acknowledgment
struct PollResult {
    bool ok;
    bool acknowledged;
    String errorMsg;
};

class PushoverClient {
public:
    PushoverClient();

    // Override the compile-time credentials with runtime values.
    // Copies into internal fixed buffers — safe to call with config.h defaults.
    void setCredentials(const char* appToken, const char* userKey);

    // Send a notification.
    // priority: use PO_PRIORITY_* constants from config.h
    // For emergency (priority=2), receipt will be populated on success.
    SendResult send(const String& title,
                    const String& message,
                    int priority = 0,
                    int retry   = 30,
                    int expire  = 300);

    // Poll a receipt token to check if the user has acknowledged.
    PollResult pollReceipt(const String& receipt);

private:
    char _appToken[36];
    char _userKey[36];
};
