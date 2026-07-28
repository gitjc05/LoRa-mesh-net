# LoRa Mesh Net ICD

This document defines the application payloads used by LoRa Mesh Net and the
TAK Cursor-on-Target (CoT) conversion performed by `mesh_net`.

## Meshtastic Transport

Application messages are sent through a Meshtastic radio over the USB serial
API. The project uses these Meshtastic application ports:

| Port | Name | Use |
| ---: | --- | --- |
| `1` | `TEXT_MESSAGE_APP` | GeoChat text |
| `256` | `PRIVATE_APP` | Packed geolocation payload |

The application sends on Meshtastic channel index `1` by default. That channel
is expected to be the configured private group channel on every participating
radio.

## Geolocation Payload

The geolocation payload is exactly `17` bytes.

```text
+--------+--------+--------+----------------+----------------+--------+----------------+
| byte 0 | byte 1 | byte 2 | bytes 3 - 6    | bytes 7 - 10   | 11-12  | bytes 13 - 16  |
+--------+--------+--------+----------------+----------------+--------+----------------+
| tId    | type   | flags  | lon float LE   | lat float LE   | rsvd   | hae float LE   |
+--------+--------+--------+----------------+----------------+--------+----------------+
```

| Byte Index | Size | Field | Encoding |
| ---: | ---: | --- | --- |
| `0` | `1` | `tId` | Unsigned 8-bit track ID |
| `1` | `1` | `type` | Unsigned 8-bit track type |
| `2` bit `7` | `1 bit` | `takForward` | Boolean. `1` forwards to TAK CoT UDP, `0` does not |
| `2` bits `0-6` | `7 bits` | `pred` | Unsigned 7-bit prediction code, range `0-127` |
| `3-6` | `4` | `lon` | IEEE-754 32-bit float, little-endian |
| `7-10` | `4` | `lat` | IEEE-754 32-bit float, little-endian |
| `11-12` | `2` | `rsvd` | Reserved, transmitted as `0x00 0x00` |
| `13-16` | `4` | `hae` | IEEE-754 32-bit float, little-endian |

Byte `2` is packed as:

```text
bit:    7        6 5 4 3 2 1 0
        +--------+-------------+
field:  takFwd   pred[6:0]
        +--------+-------------+
```

Packing rule:

```text
byte2 = (takForward ? 0x80 : 0x00) | (prediction_code & 0x7F)
```

Unpacking rule:

```text
takForward     = (byte2 & 0x80) != 0
predictionCode = byte2 & 0x7F
```

## Console Geolocation Command

`mesh_net` sends geolocation payloads with:

```text
/geo <tId> <type> <pred 0-127> <lon> <lat> <hae> [takForward 0|1]
```

Example without TAK forwarding:

```text
/geo 4 1 2 -77.0365 38.8977 14.25
```

Example with TAK forwarding enabled:

```text
/geo 4 1 2 -77.0365 38.8977 14.25 1
```

## TAK CoT Forwarding

When `mesh_net` receives a geolocation payload whose `takForward` flag is set,
it converts the unpacked geolocation message to TAK Cursor-on-Target XML and
sends it as a UDP datagram to:

```text
IP:   127.0.0.1
Port: 4242
```

The UDP controller is send-only. It does not bind, listen, receive, retry, or
maintain session state.

## TAK CoT Field Mapping

| CoT Field | Source |
| --- | --- |
| `event.version` | Constant `2.0` |
| `event.uid` | `mesh-<sender-node-hex>-track-<tId>` |
| `event.type` | Derived from geolocation `type` |
| `event.time` | Local system time converted to UTC |
| `event.start` | Same value as `event.time` |
| `event.stale` | `event.time + 2 minutes` |
| `event.how` | Constant `m-g` |
| `point.lat` | Geolocation `lat` |
| `point.lon` | Geolocation `lon` |
| `point.hae` | Geolocation `hae` |
| `point.ce` | Constant `9999999.0` |
| `point.le` | Constant `9999999.0` |
| `detail.contact.callsign` | `mesh-<sender-node-hex>` |
| `detail.remarks` | Track ID and prediction code |

Current CoT type mapping:

| Geolocation `type` | CoT `type` |
| ---: | --- |
| `1` | `a-f-G-U-C` |
| `2` | `a-h-G-U-C` |
| any other value | `a-u-G` |

Example CoT output:

```xml
<event version="2.0" uid="mesh-ac9880f5-track-4" type="a-f-G-U-C" time="2026-07-27T20:12:00Z" start="2026-07-27T20:12:00Z" stale="2026-07-27T20:14:00Z" how="m-g"><point lat="38.8977000" lon="-77.0365000" hae="14.2500000" ce="9999999.0" le="9999999.0"/><detail><contact callsign="mesh-ac9880f5"/><remarks>track_id=4 prediction_code=2</remarks></detail></event>
```
