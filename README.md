# esp32-wol

ESP32 firmware that joins a WireGuard VPN and, from there, wakes a computer on the LAN and learns and replays infrared remotes, such as an air conditioner's.

The board sits at home and opens the tunnel itself, so the router needs no port forwarding to it and the computer can stay off until it is needed.

![ESP32 dev board on a breadboard with an infrared receiver and an infrared LED](docs/breadboard.jpg)

> **Status: proof of concept.** It runs on a breadboard. I built it to learn FreeRTOS and it did that job. See [Status and next steps](#status-and-next-steps).

## How it works

```mermaid
flowchart LR
    client[VPN client] -->|WireGuard| server[WireGuard server]
    server -->|WireGuard| esp[ESP32]
    esp -->|magic packet| pc[Computer on the LAN]
    esp -->|38 kHz infrared| ac[Air conditioner]
    remote[Original remote] -->|learn| esp
```

`setup()` connects to WiFi, starts the tunnel and creates three FreeRTOS tasks. All of them are pinned to core 1, which leaves core 0 to the WiFi stack.

| Task | Priority | Stack | Job |
| --- | --- | --- | --- |
| `trig_listen` | 1 | 4 KB | Waits for a UDP datagram from the VPN and broadcasts the magic packet |
| `http_server` | 1 | 8 KB | Serves the infrared REST API |
| `watchdog` | 2 | 4 KB | Sends a probe through the tunnel every 60 s and reboots after 3 failures in a row |

The watchdog does not wait for a reply. The WireGuard library refuses to send without a valid session, so a dead tunnel shows up as a failed send once the session expires, after 180 s.

## Usage

These examples use the addresses and ports of `secrets.example.h`. Requests from outside the VPN subnet are rejected.

### Wake the computer

Any UDP datagram to the trigger port works, whatever its content:

```bash
echo -n wake | nc -u -w1 10.10.0.10 9000
```

### Infrared

| Method | Path | Result |
| --- | --- | --- |
| `GET` | `/ir/commands` | Lists the saved commands |
| `POST` | `/ir/learn?name=ac_on` | Listens for 10 s and saves the signal it receives |
| `POST` | `/ir/send?name=ac_on` | Replays a saved signal |
| `DELETE` | `/ir/command?name=ac_on` | Deletes a saved signal |

```bash
curl -X POST 'http://10.10.0.10:8080/ir/learn?name=ac_on'   # now press the button on the remote
curl -X POST 'http://10.10.0.10:8080/ir/send?name=ac_on'
```

Signals are stored raw in flash (NVS), so the firmware does not need to know the protocol of the remote. Names have 1 to 15 letters, digits, `_` or `-`, because they are used as NVS keys.

## Build

You need [PlatformIO](https://platformio.org/) and a board compatible with `esp32dev`.

1. Create a key pair for the ESP32. The first line it prints is the private key and the second one is the public key:

   ```bash
   wg genkey | tee /dev/stderr | wg pubkey
   ```

2. Add the ESP32 as a peer on the WireGuard server:

   ```ini
   [Peer]
   PublicKey = <public key of the ESP32>
   AllowedIPs = 10.10.0.10/32
   ```

3. Copy the template and fill it in. Git ignores `secrets.h`:

   ```bash
   cp include/secrets.example.h include/secrets.h
   ```

4. Build, flash and open the serial monitor:

   ```bash
   pio run -t upload
   pio device monitor
   ```

Pins, timeouts and power saving are in `include/config.h`. The computer also needs Wake-on-LAN enabled in its firmware and network card.

## Hardware

### Breadboard

| Part | Connection |
| --- | --- |
| VS1838B infrared receiver | Output to GPIO 23, powered from 3.3 V |
| Infrared LED | GPIO 22, with series resistance |

### Schematic

[`esp32-wol-ac/`](esp32-wol-ac/) has the KiCad 10 project of a standalone board, designed but never built:

- ESP32-WROOM-32 module, powered over USB-C through an LM1117 3.3 V regulator.
- Three infrared LEDs switched by a BSS138 MOSFET on GPIO 22, so the pin does not drive them directly.
- Header for the VS1838B on GPIO 23.
- UART header with `EN` and `IO0` for flashing, as the board has no USB-serial chip.

The repository has the schematic only, without a PCB layout, and some parts still have no footprint assigned.

## Limitations

- Wake-on-LAN is a UDP trigger. It is not part of the REST API.
- Access control is the source address and nothing else: any VPN peer can use the board. There are no users or tokens.
- The firmware waits 3 s for the tunnel and does not check the handshake. If it failed, the watchdog reboots the board later.
- Learning a command blocks the HTTP server until a signal arrives or the 10 s run out.
- The WireGuard library does not support preshared keys, and it sends all traffic outside the LAN through the tunnel.

## Status and next steps

The first stage was the firmware: tasks, priorities, a watchdog, and a VPN on a microcontroller. I learned what I wanted from it, so I stopped at the breadboard.

The second stage is the physical board. It needs a soldering iron and a better-stocked electronics kit, and I would rather buy those when I have more than one project for them. What is left:

- [ ] Assign the missing footprints and lay out the PCB
- [ ] Order the board and solder it
- [ ] Add Wake-on-LAN to the REST API

## About the commit history

The history looks odd: two commits in June 2026 and the rest on a single day in December. This is why:

- I wrote the firmware in a private repository, with the credentials and addresses of my own network committed in `config.h`.
- To publish it, I rebuilt the history in a new repository. The second June commit keeps its original date and message, but it has example values in `config.h` and leaves out `compile_commands.json`, a generated file full of local paths. The rest of its code is untouched.
- The December commits get the project ready to be public: private settings moved out of the code, two fixes, pinned versions, the schematic and this README. The schematic is older than its commit.

## License

[MIT](LICENSE)
