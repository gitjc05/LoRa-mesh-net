# Mesh Comm Communication Flow

This document shows how `mesh_net` communicates through a USB-connected Muzi
Works Base DUO running Meshtastic firmware.

## System Overview

```text
 Host A                                                         Host B
 +---------------------+                                        +---------------------+
 | mesh_net console    |                                        | mesh_net console    |
 |                     |                                        |                     |
 | [private ch1] > hi  |                                        | received: hi        |
 +----------+----------+                                        +----------^----------+
            |                                                              |
            v                                                              |
 +---------------------+                                        +----------+----------+
 | mesh_comm static    |                                        | mesh_comm static    |
 | library             |                                        | library             |
 |                     |                                        |                     |
 | - protobuf subset   |                                        | - protobuf subset   |
 | - serial framing    |                                        | - receive queue     |
 +----------+----------+                                        +----------^----------+
            | USB serial API                                               |
            | 115200 baud, 8N1                                              |
            v                                                              |
 +---------------------+                                        +----------+----------+
 | Base DUO A          |                                        | Base DUO B          |
 | Meshtastic firmware |                                        | Meshtastic firmware |
 |                     |                                        |                     |
 | ch0: public         |                                        | ch0: public         |
 | ch1: mesh-net PSK   |                                        | ch1: mesh-net PSK   |
 +----------+----------+                                        +----------^----------+
            |                                                              |
            |       LoRa broadcast: encrypted payload on private ch1        |
            +--------------------------------------------------------------+
```

The host programs exchange Meshtastic API frames with their local DUOs over
USB. The DUO firmware handles LoRa modulation, encryption, decryption, and mesh
relay behavior.

## Channel Boundary

```text
             Application selects logical channel index
                               |
             +-----------------+-----------------+
             |                                   |
             v                                   v
 +-------------------------+         +-------------------------+
 | ch0: public primary     |         | ch1: private secondary  |
 | default LongFast key    |         | mesh-net shared PSK     |
 |                         |         |                         |
 | selected by /public     |         | default application     |
 | not confidential        |         | mode; selected by       |
 |                         |         | /private                |
 +-------------------------+         +-------------------------+
```

The application sends group broadcasts. On private channel `1`, the DUO
encrypts payloads with the provisioned Meshtastic channel PSK. Nearby radios
can detect or relay encrypted RF traffic, but radios without that PSK cannot
decode the payload.

The PSK is provisioned onto each authorized DUO with the Meshtastic CLI. It is
not compiled into `mesh_net` and should not be committed to the repository.

## Outbound Message Path

Normal console text follows this path:

```text
 User types a line
        |
        v
 src/main.cpp
        |
        | MeshComm::send_geo_chat(text)
        v
 src/mesh_comm.cpp
        |
        | select port 1 (TEXT_MESSAGE_APP)
        | select active logical channel (private ch1 by default)
        | assign nonzero packet ID
        v
 src/protocol.cpp
        |
        | Encode:
        |   Data
        |     portnum = 1
        |     payload = UTF-8 text bytes
        |   MeshPacket
        |     to = broadcast node
        |     channel = selected channel index
        |     id = randomized packet ID
        |     hop_limit = 3
        |   ToRadio
        v
 Meshtastic serial frame
        |
        | 0x94 0xC3 <size high> <size low> <protobuf bytes>
        v
 USB serial port
        |
        v
 Base DUO firmware
        |
        | Encrypt payload with selected channel PSK
        | Transmit LoRa broadcast
        v
 Nearby Meshtastic radios
```

The `/geo` command follows the same path but encodes the application payload
from `ICD.txt` and selects Meshtastic `PRIVATE_APP` port `256`.

## Inbound Message Path

```text
 LoRa transmission
        |
        v
 Base DUO firmware
        |
        | Receive packet
        | Decrypt when a configured channel PSK matches
        | Forward decoded Meshtastic packet over USB
        v
 USB serial port
        |
        v
 SerialFrameDecoder
        |
        | Ignore unrelated serial bytes
        | Synchronize on 0x94 0xC3
        | Reassemble complete protobuf frame
        v
 protocol::decode_from_radio()
        |
        | Decode FromRadio -> MeshPacket -> Data
        v
 MeshComm receive queue
        |
        | Normalize GeoChat or geolocation message
        v
 mesh_net receiver thread
        |
        | Drain queue every 50 ms
        | Render message and redraw prompt
        v
 Console
```

## Startup Handshake

```text
 mesh_net                         Base DUO firmware
    |                                    |
    | Open USB serial device             |
    | Assert DTR and RTS on Windows       |
    |                                    |
    | 32 wake bytes                      |
    |----------------------------------->|
    |                                    |
    | ToRadio.want_config(config_nonce)  |
    |----------------------------------->|
    |                                    |
    | FromRadio configuration frames     |
    |<-----------------------------------|
    |                                    |
    | FromRadio.config_complete_id       |
    |<-----------------------------------|
    |                                    |
    | ToRadio.heartbeat(empty)            |
    |----------------------------------->|
    |                                    |
    | heartbeat every 60 seconds         |
    |----------------------------------->|
```

The application only decodes the Meshtastic protobuf fields required by its
runtime behavior. Unknown protobuf fields with recognized wire types are
skipped so newer firmware can add fields without breaking the client.

## Thread Model

```text
 +-------------------------------+
 | Main thread                   |
 |                               |
 | - waits in getline()          |
 | - sends user messages         |
 | - handles /public, /private   |
 | - handles /geo and /quit      |
 +---------------+---------------+
                 |
                 | shared MeshComm instance
                 |
 +---------------v---------------+
 | MeshComm reader thread        |
 |                               |
 | - reads USB serial chunks     |
 | - rebuilds API frames         |
 | - decodes application packets |
 | - queues received messages    |
 | - sends periodic heartbeats   |
 +---------------+---------------+
                 |
                 | thread-safe receive queue
                 |
 +---------------v---------------+
 | Console receiver thread       |
 |                               |
 | - drains poll_received()      |
 | - prints incoming traffic     |
 | - redraws the active prompt   |
 +-------------------------------+
```

Serial writes are protected by a mutex because both user sends and reader-thread
heartbeats use the same USB transport. Console rendering is protected
separately so an incoming message does not corrupt a partially typed line.

## Source Map

```text
 include/mesh_comm/mesh_comm.hpp   Public client API
 include/mesh_comm/protocol.hpp    Meshtastic serial/protobuf interface
 include/mesh_comm/geolocation.hpp ICD application payload API

 src/main.cpp                      Console application
 src/mesh_comm.cpp                 Client lifecycle and receive thread
 src/protocol.cpp                  Minimal protobuf codec and serial framing
 src/serial_port.cpp               Windows and Linux USB serial backends
 src/geolocation.cpp               ICD payload encoder and decoder

 tests/mesh_comm_tests.cpp         Codec and protocol regression vectors
```
