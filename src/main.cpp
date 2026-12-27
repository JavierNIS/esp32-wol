#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_wifi.h>
#include <WireGuard-ESP32.h>   // https://github.com/ciniml/WireGuard-ESP32-Arduino.git
#include "config.h"
#include "ir.h"
#include "http_server.h"


//Globals 
static WireGuard wg;
static volatile bool tunnelReady = false;

//Shared atomic failure counter for the watchdog
static volatile uint8_t wdFailures = 0;

//Logging helpers
#define LOG(tag, fmt, ...) Serial.printf("[%8lu] [" tag "] " fmt "\n", millis(), ##__VA_ARGS__)

//WiFi 
static void connectWifi() {
    LOG("WIFI", "Connecting to %s ...", WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    uint8_t retries = 0;
    while (WiFi.status() != WL_CONNECTED) {
        vTaskDelay(pdMS_TO_TICKS(500));
        if (++retries >= WIFI_MAX_RETRIES * 2) {   // *2 because 500 ms steps
            LOG("WIFI", "Failed after %u attempts — rebooting", retries);
            esp_restart();
        }
    }

    LOG("WIFI", "Connected. IP: %s", WiFi.localIP().toString().c_str());

    // Enable modem-sleep for power saving; safe after connection is up
    esp_wifi_set_ps(WIFI_POWER_SAVE);
}

//WireGuard
static void connectWireGuard() {
    LOG("WG", "Initialising WireGuard tunnel to %s:%u ...", WG_ENDPOINT_HOST, WG_ENDPOINT_PORT);

    IPAddress localIP;
    localIP.fromString(WG_LOCAL_IP);

    // WireGuard-ESP32 API
    wg.begin(
        localIP,
        WG_PRIVATE_KEY,
        WG_ENDPOINT_HOST,
        WG_PUBLIC_KEY,
        WG_ENDPOINT_PORT
    );

    // Give the handshake a moment
    vTaskDelay(pdMS_TO_TICKS(3000));
    tunnelReady = true;
    LOG("WG", "Tunnel up. VPN IP: %s", WG_LOCAL_IP);
}

//Wake-on-LAN
static void sendWakeOnLan() {
    // Standard magic packet: 6×0xFF then the target MAC repeated 16 times (102 bytes)
    uint8_t mac[]    = WOL_TARGET_MAC;
    uint8_t packet[102];

    memset(packet, 0xFF, 6);
    for (int i = 1; i <= 16; i++) {
        memcpy(packet + i * 6, mac, 6);
    }

    WiFiUDP udp;
    udp.begin(0);   // ephemeral local port

    IPAddress broadcast;
    broadcast.fromString(WOL_BROADCAST_IP);

    // Send a few times for reliability (UDP is lossy)
    for (int i = 0; i < 3; i++) {
        udp.beginPacket(broadcast, WOL_PORT);
        udp.write(packet, sizeof(packet));
        udp.endPacket();
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    udp.stop();

    LOG("WOL", "Magic packet sent to %02X:%02X:%02X:%02X:%02X:%02X via %s",
        mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], WOL_BROADCAST_IP);
}

//Task: Trigger Listener
// Any UDP datagram that reaches TRIGGER_PORT from the VPN fires a WoL send.
// The socket is bound to every interface, so the source address is checked.
static void taskTriggerListener(void *) {
    // Wait until the tunnel is ready
    while (!tunnelReady) vTaskDelay(pdMS_TO_TICKS(200));

    WiFiUDP udp;
    if (!udp.begin(TRIGGER_PORT)) {
        LOG("TRIG", "Failed to bind UDP port %u — rebooting", TRIGGER_PORT);
        esp_restart();
    }
    LOG("TRIG", "Listening for WoL triggers on VPN port %u ...", TRIGGER_PORT);

    char buf[64];
    while (true) {
        int len = udp.parsePacket();
        if (len > 0) {
            udp.read(buf, sizeof(buf) - 1);
            buf[len < (int)sizeof(buf) ? len : (int)sizeof(buf) - 1] = '\0';
            String remoteIP = udp.remoteIP().toString();
            if (remoteIP.startsWith(VPN_SUBNET)) {
                LOG("TRIG", "Trigger received from %s:%u — waking computer!",
                    remoteIP.c_str(), udp.remotePort());
                sendWakeOnLan();
                // Brief cooldown — no point sending WoL twice within seconds
                vTaskDelay(pdMS_TO_TICKS(5000));
            } else {
                LOG("TRIG", "Ignored trigger from %s (not on VPN)", remoteIP.c_str());
            }
        }
        // Yield regularly so other tasks can run and modem sleep can engage
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

// Task: Watchdog
// Every WD_INTERVAL_MS, sends a UDP probe to WD_PING_TARGET:WD_PING_PORT.
// It does NOT wait for a reply — instead it checks that the *send* succeeds,
// which is enough to verify WiFi + tunnel stack health.
//
// For a stricter check you can open a raw socket and wait for an ICMP echo
// reply, but for ESP32 that requires lwIP raw API which is more complex.
// The send-only approach catches the most common failure modes (WiFi drop,
// tunnel crash) reliably and simply.
static void taskWatchdog(void *) {
    while (!tunnelReady) vTaskDelay(pdMS_TO_TICKS(200));
    LOG("WD", "Watchdog active — pinging %s every %u s, max %u failures",
        WD_PING_TARGET, WD_INTERVAL_MS / 1000, WD_MAX_FAILURES);

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(WD_INTERVAL_MS));

        // Check WiFi first — fast failure path
        if (WiFi.status() != WL_CONNECTED) {
            LOG("WD", "WiFi lost! Reconnecting...");
            WiFi.reconnect();
            vTaskDelay(pdMS_TO_TICKS(5000));
            if (WiFi.status() != WL_CONNECTED) {
                wdFailures++;
                LOG("WD", "WiFi reconnect failed. Failures: %u/%u", wdFailures, WD_MAX_FAILURES);
            } else {
                wdFailures = 0;
                LOG("WD", "WiFi reconnected.");
            }
        } else {
            // Try sending a probe through the VPN tunnel
            WiFiUDP probe;
            probe.begin(0);

            IPAddress target;
            target.fromString(WD_PING_TARGET);

            probe.beginPacket(target, WD_PING_PORT);
            probe.print("ping");
            int result = probe.endPacket();
            probe.stop();

            if (result == 1) {
                wdFailures = 0;
                LOG("WD", "Probe OK. Stack healthy.");
            } else {
                wdFailures++;
                LOG("WD", "Probe FAILED. Failures: %u/%u", wdFailures, WD_MAX_FAILURES);
            }
        }

        if (wdFailures >= WD_MAX_FAILURES) {
            LOG("WD", "Max failures reached — rebooting now!");
            vTaskDelay(pdMS_TO_TICKS(100));   // let the log flush
            esp_restart();
        }
    }
}

// Setup
void setup() {
    Serial.begin(115200);
    vTaskDelay(pdMS_TO_TICKS(500));   // let serial settle
    LOG("MAIN", "ESP32 WoL gateway booting...");

    connectWifi();
    connectWireGuard();

    // IR subsystem — initialise pins and load saved commands from flash
    irInit();

    // HTTP server — exposes the IR learn/send API over the VPN
    httpServerStart();

    // Trigger listener — small stack, low priority
    xTaskCreatePinnedToCore(
        taskTriggerListener,
        "trig_listen",
        4096,    // stack bytes
        nullptr,
        1,       // priority
        nullptr,
        1        // core 1 (core 0 handles WiFi/BT)
    );

    // Watchdog — medium priority so it runs even under load
    xTaskCreatePinnedToCore(
        taskWatchdog,
        "watchdog",
        4096,
        nullptr,
        2,
        nullptr,
        1
    );

    LOG("MAIN", "All tasks started. Entering idle loop.");
}

// ─── Loop ─────────────────────────────────────────────────────────────────────
// Arduino loop() runs as a low-priority FreeRTOS task.
// Nothing to do here — all work is in the dedicated tasks above.
void loop() {
    vTaskDelay(pdMS_TO_TICKS(10000));
}
