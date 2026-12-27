#pragma once

// Copy this file to include/secrets.h and fill it in. Git ignores secrets.h.

// WiFi
#define WIFI_SSID        "your-ssid"
#define WIFI_PASSWORD    "your-password"

// WireGuard
#define WG_PRIVATE_KEY   "your-esp32-private-key"   // private key of the ESP32
#define WG_PUBLIC_KEY    "your-server-public-key"   // public key of the server
#define WG_ENDPOINT_HOST "vpn.example.com"
#define WG_ENDPOINT_PORT 51820
#define WG_LOCAL_IP      "10.10.0.10"   // address of the ESP32 inside the VPN
#define VPN_SUBNET       "10.10.0."   // prefix a client address must have to be accepted

// Wake-on-LAN
#define WOL_TARGET_MAC   { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55 }   // computer to wake
#define WOL_BROADCAST_IP "192.168.1.255"   // broadcast address of the LAN

// Ports the ESP32 listens on
#define TRIGGER_PORT     9000   // UDP: any datagram from the VPN wakes the computer
#define HTTP_PORT        8080   // TCP: infrared REST API

// Watchdog probe: a VPN peer and a UDP port. Nothing has to answer.
#define WD_PING_TARGET   "10.10.0.1"
#define WD_PING_PORT     9
