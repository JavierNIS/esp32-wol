#include "http_server.h"
#include "ir.h"
#include "config.h"

#include <Arduino.h>
#include <WebServer.h>

#define LOG_HTTP(fmt, ...) Serial.printf("[%8lu] [HTTP] " fmt "\n", millis(), ##__VA_ARGS__)

static WebServer server(HTTP_PORT);


// Guard applied to every request handler.
// Returns true and sends a 403 if the caller is not on the VPN subnet.
static bool rejectIfNotVpn() {
    String remoteIP = server.client().remoteIP().toString();
    if (!remoteIP.startsWith(VPN_SUBNET)) {
        LOG_HTTP("Rejected request from %s (not on VPN)", remoteIP.c_str());
        server.send(403, "application/json", "{\"error\":\"forbidden\"}");
        return true;
    }
    return false;
}

// Convenience wrappers for JSON responses.
static void sendOk(const String &body = "{\"ok\":true}") {
    server.send(200, "application/json", body);
}
static void sendError(int code, const String &message) {
    server.send(code, "application/json", "{\"error\":\"" + message + "\"}");
}


// GET /ir/commands
// Returns the list of saved command names as a JSON array.
static void handleListCommands() {
    if (rejectIfNotVpn()) return;
    LOG_HTTP("GET /ir/commands from %s", server.client().remoteIP().toString().c_str());
    sendOk(irListCommands());
}

// POST /ir/learn?name=<command_name>
// Puts the receiver into listen mode for IR_LEARN_TIMEOUT ms.
// The caller must send the IR signal within that window.
static void handleLearn() {
    if (rejectIfNotVpn()) return;

    String name = server.arg("name");
    if (name.isEmpty()) {
        sendError(400, "missing parameter: name");
        return;
    }
    if (!irIsValidName(name)) {
        sendError(400, "invalid name: use 1 to 15 letters, digits, '_' or '-'");
        return;
    }

    LOG_HTTP("POST /ir/learn?name=%s from %s",
             name.c_str(), server.client().remoteIP().toString().c_str());

    // irLearn blocks for up to IR_LEARN_TIMEOUT ms — acceptable here
    // because learning is an explicit, infrequent user action.
    switch (irLearn(name)) {
        case IrLearnResult::Saved:
            sendOk("{\"ok\":true,\"saved\":\"" + name + "\"}");
            break;
        case IrLearnResult::NoSignal:
            sendError(408, "timeout — no IR signal received");
            break;
        case IrLearnResult::StorageError:
            sendError(500, "could not save the command to flash");
            break;
    }
}

// POST /ir/send?name=<command_name>
// Replays the stored raw signal for the given command name.
static void handleSend() {
    if (rejectIfNotVpn()) return;

    String name = server.arg("name");
    if (name.isEmpty()) {
        sendError(400, "missing parameter: name");
        return;
    }

    LOG_HTTP("POST /ir/send?name=%s from %s",
             name.c_str(), server.client().remoteIP().toString().c_str());

    if (irSend(name)) {
        sendOk("{\"ok\":true,\"sent\":\"" + name + "\"}");
    } else {
        sendError(404, "command not found: " + name);
    }
}

// DELETE /ir/command?name=<command_name>
// Removes the stored command from flash.
static void handleDelete() {
    if (rejectIfNotVpn()) return;

    String name = server.arg("name");
    if (name.isEmpty()) {
        sendError(400, "missing parameter: name");
        return;
    }

    LOG_HTTP("DELETE /ir/command?name=%s from %s",
             name.c_str(), server.client().remoteIP().toString().c_str());

    if (irDelete(name)) {
        sendOk("{\"ok\":true,\"deleted\":\"" + name + "\"}");
    } else {
        sendError(404, "command not found: " + name);
    }
}

// Catch-all for any route that does not match.
static void handleNotFound() {
    if (rejectIfNotVpn()) return;
    sendError(404, "route not found");
}


static void taskHttpServer(void *) {
    server.on("/ir/commands",       HTTP_GET,    handleListCommands);
    server.on("/ir/learn",          HTTP_POST,   handleLearn);
    server.on("/ir/send",           HTTP_POST,   handleSend);
    server.on("/ir/command",        HTTP_DELETE, handleDelete);
    server.onNotFound(handleNotFound);

    server.begin();
    LOG_HTTP("Listening on port %u (VPN only)", HTTP_PORT);

    while (true) {
        server.handleClient();
        // Short yield so other tasks at equal priority get CPU time.
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}


void httpServerStart() {
    xTaskCreatePinnedToCore(
        taskHttpServer,
        "http_server",
        8192,    // larger stack than WoL task — WebServer allocates on stack
        nullptr,
        1,       // same priority as the trigger listener
        nullptr,
        1        // core 1, same as the rest of the network tasks
    );
}
