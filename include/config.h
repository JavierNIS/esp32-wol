#pragma once

//WiFi
#define WIFI_SSID        "your-ssid"
#define WIFI_PASSWORD    "your-password"
#define WIFI_MAX_RETRIES  10           // reboots after this many consecutive failures

//WireGuard
#define WG_PRIVATE_KEY   "your-esp32-private-key"   // esp32 private key
#define WG_PUBLIC_KEY    "your-server-public-key"   // server/peer public key
#define WG_PRESHARED_KEY ""                            // leave empty if unused
#define WG_ENDPOINT_HOST "vpn.example.com"             // WireGuard server hostname/IP
#define WG_ENDPOINT_PORT  51820
#define WG_LOCAL_IP      "10.10.0.10"                   // IP assigned to this ESP32 in the VPN
#define WG_LOCAL_NETMASK "255.255.255.0"
#define WG_LOCAL_GW      "10.10.0.1"
#define WG_KEEPALIVE_SEC  25                           // PersistentKeepalive — keep NAT hole open

// Wake-on-LAN 
// MAC of the computer to wake, as 6 bytes
#define WOL_TARGET_MAC   { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55 }
#define WOL_BROADCAST_IP "192.168.1.255"               // LAN broadcast
#define WOL_PORT          9                            // standard WoL port

//Trigger listener
// Any UDP packet received on this VPN port triggers a WoL send.
// From any VPN peer: echo -n "wake" | nc -u 10.10.0.10 9000
#define TRIGGER_PORT      9000

// Watchdog
#define WD_PING_TARGET   "10.10.0.1"                    // VPN peer to ping
#define WD_PING_PORT      9                         // must have something listening, or use ICMP
#define WD_INTERVAL_MS   (60 * 1000)                   // check every 60 s
#define WD_MAX_FAILURES   3                            // reboot after this many consecutive failures
#define WD_TIMEOUT_MS     5000                         // socket timeout per attempt

// Infrared
#define IR_EMIT_PIN       22           // GPIO for the IR LED emitter
#define IR_RECV_PIN       23           // GPIO for the IR receiver (VS1838B output)
#define IR_LEARN_TIMEOUT  10000        // ms to wait for a signal when learning

// HTTP server
#define HTTP_PORT         8080         // port the REST API listens on
#define VPN_SUBNET        "10.10.0."    // prefix used to validate request origin

// Power saving 
// WIFI_PS_MIN_MODEM : DTIM-based sleep, ~5–20 mA average. Recommended.
// WIFI_PS_MAX_MODEM : more aggressive, higher latency, ~2–10 mA.
// WIFI_PS_NONE      : disable for debugging.
#define WIFI_POWER_SAVE  WIFI_PS_MIN_MODEM
