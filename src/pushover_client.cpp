#include "pushover_client.h"
#include "config.h"
#include "led_controller.h"
#include "web_server.h"
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>

extern LedController led;

static const char* PO_HOST = "api.pushover.net";
static const int   PO_PORT = 443;

PushoverClient::PushoverClient() {
    _appToken[0] = '\0';  // set at runtime via setCredentials()
    _userKey[0]  = '\0';
}

void PushoverClient::setCredentials(const char* appToken, const char* userKey) {
    strlcpy(_appToken, appToken, sizeof(_appToken));
    strlcpy(_userKey,  userKey,  sizeof(_userKey));
}

// Wait up to timeoutMs for at least one byte, pumping the LED while blocked.
static bool waitForData(WiFiClientSecure& client, unsigned long timeoutMs) {
    unsigned long deadline = millis() + timeoutMs;
    while (!client.available() && millis() < deadline) {
        led.update();
        delay(10);
    }
    return client.available() > 0;
}

// Skip HTTP response headers.  Call only after waitForData() has returned true
// so that header bytes are already in the buffer.
static void skipHeaders(WiFiClientSecure& client) {
    while (client.connected() || client.available()) {
        String line = client.readStringUntil('\n');
        // The blank line separating headers from body is "\r\n",
        // which readStringUntil('\n') returns as "\r".
        if (line == "\r" || line.isEmpty()) break;
    }
}

// Read the full response body until the connection is closed or idle timeout.
// IMPORTANT: check (connected || available) — on ESP8266, connected() goes
// false as soon as the server closes its end, even while bytes are still
// sitting in the local TCP buffer.
static String readBody(WiFiClientSecure& client) {
    String body;
    unsigned long deadline = millis() + 5000UL;
    while ((client.connected() || client.available()) && millis() < deadline) {
        if (client.available()) {
            body += (char)client.read();
            deadline = millis() + 1000UL;  // reset idle timer on each byte
        } else {
            led.update();
            delay(10);
        }
    }
    return body;
}

// POST to Pushover using HTTP/1.0 (avoids chunked transfer encoding).
static String httpsPost(const String& path, const String& body, String& errOut) {
    WiFiClientSecure client;
    client.setInsecure();

    if (!client.connect(PO_HOST, PO_PORT)) {
        errOut = "Connection failed";
        return "";
    }

    // HTTP/1.0: no chunked encoding, connection closes after response.
    client.print(String("POST ") + path + " HTTP/1.0\r\n"
                 "Host: "           + PO_HOST         + "\r\n"
                 "Content-Type: application/x-www-form-urlencoded\r\n"
                 "Content-Length: " + body.length()   + "\r\n"
                 "\r\n"             + body);

    if (!waitForData(client, 8000UL)) {
        errOut = "Response timeout";
        client.stop();
        return "";
    }
    skipHeaders(client);
    String response = readBody(client);
    client.stop();

    if (response.isEmpty()) {
        errOut = "Empty response body";
        appLog("[PO] POST: empty body");
    }
    return response;
}

// GET from Pushover using HTTP/1.0.
static String httpsGet(const String& path, String& errOut) {
    WiFiClientSecure client;
    client.setInsecure();

    if (!client.connect(PO_HOST, PO_PORT)) {
        errOut = "Connection failed";
        return "";
    }

    client.print(String("GET ") + path + " HTTP/1.0\r\n"
                 "Host: " + PO_HOST + "\r\n"
                 "\r\n");

    if (!waitForData(client, 8000UL)) {
        errOut = "Response timeout";
        client.stop();
        return "";
    }
    skipHeaders(client);
    String response = readBody(client);
    client.stop();

    if (response.isEmpty()) errOut = "Empty response body";
    return response;
}

// URL-encode a string for form body use.
static String urlEncode(const String& s) {
    String encoded;
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded += c;
        } else {
            char buf[4];
            snprintf(buf, sizeof(buf), "%%%02X", (unsigned char)c);
            encoded += buf;
        }
    }
    return encoded;
}

SendResult PushoverClient::send(const String& title,
                                const String& message,
                                int priority,
                                int retry,
                                int expire) {
    SendResult result = {false, "", ""};

    String body =
        "token="    + urlEncode(_appToken) +
        "&user="    + urlEncode(_userKey) +
        "&title="   + urlEncode(title) +
        "&message=" + urlEncode(message) +
        "&priority=" + String(priority);

    if (priority == PO_PRIORITY_EMERGENCY) {
        body += "&retry="  + String(retry);
        body += "&expire=" + String(expire);
    }

    String errMsg;
    String response = httpsPost("/1/messages.json", body, errMsg);

    appLog(String("[PO] send resp: ") + response);

    if (response.isEmpty()) {
        result.errorMsg = errMsg.isEmpty() ? "Empty response" : errMsg;
        return result;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, response);
    if (err) {
        result.errorMsg = String("JSON error: ") + err.c_str();
        return result;
    }

    if (doc["status"].as<int>() == 1) {
        result.ok = true;
        if (priority == PO_PRIORITY_EMERGENCY && doc["receipt"].is<const char*>()) {
            result.receipt = doc["receipt"].as<String>();
        }
    } else {
        result.errorMsg = doc["errors"][0] | "Unknown error";
    }

    return result;
}

PollResult PushoverClient::pollReceipt(const String& receipt) {
    PollResult result = {false, false, ""};

    String path = "/1/receipts/" + receipt + ".json?token=" + String(_appToken);
    String errMsg;
    String response = httpsGet(path, errMsg);

    appLog(String("[PO] poll resp: ") + response);

    if (response.isEmpty()) {
        result.errorMsg = errMsg.isEmpty() ? "Empty response" : errMsg;
        return result;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, response);
    if (err) {
        result.errorMsg = String("JSON error: ") + err.c_str();
        return result;
    }

    if (doc["status"].as<int>() == 1) {
        result.ok = true;
        result.acknowledged = (doc["acknowledged"].as<int>() == 1);
    } else {
        result.errorMsg = doc["errors"][0] | "Unknown error";
    }

    return result;
}
