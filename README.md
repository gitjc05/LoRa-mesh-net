# LoRa Mesh Net

LoRa Mesh Net is a C++20 Meshtastic client for USB-connected Muzi Works Base DUO
radios. It talks directly to the Meshtastic serial API, builds a reusable static
library, and provides console executables for private GeoChat messaging and
range-test acknowledgments.

Python is not required at runtime. The official Meshtastic Python CLI is used
only for radio provisioning and diagnostics.

## Features

- Native C++ Meshtastic serial API client
- Windows and Linux serial-device support
- Static library target: `mesh_comm`
- Interactive console target: `mesh_net`
- Private-channel ACK responder target: `mesh_range_test`
- Private group communication on Meshtastic channel `1` by default
- Optional public Meshtastic communication with `/public`
- GeoChat text over Meshtastic `TEXT_MESSAGE_APP` port `1`
- ICD payload transmission over Meshtastic `PRIVATE_APP` port `256`
- TAK CoT UDP forwarding to `127.0.0.1:4242` for flagged geolocation messages
- Asynchronous receive handling while the user types

See [docs/COMMUNICATION_FLOW.md](docs/COMMUNICATION_FLOW.md) for an ASCII block
diagram of the USB, protocol, encryption, LoRa, and receive-thread paths.

## Hardware

Required hardware:

- Muzi Works Base DUO running Meshtastic firmware
- USB data cable
- Suitable antenna attached before transmitting

Typical serial device names:

```text
Windows: COM4
Linux:   /dev/ttyACM0
```

## Channel Layout

Each authorized radio should use this channel layout:

| Index | Role | Name | Purpose |
| --- | --- | --- | --- |
| `0` | Primary | Default `LongFast` | Optional public Meshtastic communication |
| `1` | Secondary | `mesh-net` | Private group communication |

`mesh_net` and `mesh_range_test` use private channel `1` by default. Nearby
radios may detect or relay encrypted radio traffic, but only radios provisioned
with the private channel PSK can decrypt private-channel payloads.

Do not commit private channel keys to the repository.

## Meshtastic CLI

Install the official CLI in a virtual environment before provisioning radios.

### Windows

```powershell
python -m venv .venv-meshtastic
.\.venv-meshtastic\Scripts\Activate.ps1
python -m pip install --upgrade pip
python -m pip install meshtastic dotmap
```

### Linux

```bash
python3 -m venv .venv-meshtastic
source .venv-meshtastic/bin/activate
python -m pip install --upgrade pip
python -m pip install meshtastic dotmap
```

## Radio Provisioning

Replace `COM4` with the local serial device, for example `/dev/ttyACM0` on
Linux. Use the legally correct region for the deployment location.

Configure the LoRa region, modem preset, and hop limit:

```powershell
meshtastic --port COM4 --set lora.region US --set lora.modem_preset LONG_FAST --set lora.hop_limit 3
```

Keep channel `0` as the public Meshtastic channel, disable MQTT forwarding, and
disable automatic built-in location precision on that public channel:

```powershell
meshtastic --port COM4 --ch-set psk default --ch-set uplink_enabled false --ch-set downlink_enabled false --ch-set module_settings.position_precision 0 --ch-index 0
```

Add the private secondary channel:

```powershell
meshtastic --port COM4 --ch-add mesh-net
```

Load the shared private PSK on channel `1`:

```powershell
meshtastic --port COM4 --ch-set name mesh-net --ch-set psk "base64:<PRIVATE_CHANNEL_PSK>" --ch-set uplink_enabled false --ch-set downlink_enabled false --ch-index 1
```

Inspect the final configuration:

```powershell
meshtastic --port COM4 --info
```

If channel `1` already exists, skip `--ch-add mesh-net` and apply the
`--ch-index 1` configuration command directly.

To generate a new private key on one radio, use:

```powershell
meshtastic --port COM4 --ch-set psk random --ch-index 1
meshtastic --port COM4 --info
```

Copy the generated Base64 PSK from `--info` to every other authorized radio
using the `base64:<PRIVATE_CHANNEL_PSK>` form.

Run the official CLI stress test against connected Meshtastic devices:

```powershell
meshtastic --test
```

## Build

### Windows

Install Visual Studio with the C++ toolchain, CMake, and Ninja. From a Visual
Studio x64 Native Tools command prompt:

```powershell
cmake --preset windows-debug
cmake --build --preset build-windows-debug
ctest --preset test-windows-debug

cmake --preset windows-release
cmake --build --preset build-windows-release
ctest --test-dir out\build\Windows\windows-release --output-on-failure
```

Release executables:

```text
out\build\Windows\windows-release\mesh_net.exe
out\build\Windows\windows-release\mesh_range_test.exe
```

### Linux

Install build tools:

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build
```

Build and test:

```bash
cmake --preset linux-debug
cmake --build --preset build-linux-debug
ctest --preset test-linux-debug

cmake --preset linux-release
cmake --build --preset build-linux-release
ctest --test-dir out/build/Linux/linux-release --output-on-failure
```

Release executables:

```text
out/build/Linux/linux-release/mesh_net
out/build/Linux/linux-release/mesh_range_test
```

## Run `mesh_net`

Start the interactive console:

```powershell
.\out\build\Windows\windows-release\mesh_net.exe
```

```bash
./out/build/Linux/linux-release/mesh_net
```

The program prompts for a serial device:

```text
COM port [COM4]:
```

or:

```text
Serial device [/dev/ttyACM0]:
```

Normal text is transmitted as GeoChat on the active channel. The prompt shows
the current outgoing channel:

```text
[private ch1] >
```

Commands:

```text
/private
/public
/geo <tId> <type> <pred 0-127> <lon> <lat> <hae> [takForward 0|1]
/quit
```

## Run `mesh_range_test`

`mesh_range_test` is a private-channel responder for field testing. It listens
for GeoChat messages on private channel `1` and replies with:

```text
ACK <received message>
```

Start the responder:

```powershell
.\out\build\Windows\windows-release\mesh_range_test.exe
```

```bash
./out/build/Linux/linux-release/mesh_range_test
```

Stop it with `Ctrl+C`.

Messages beginning with `ACK ` are ignored to prevent responder-to-responder
feedback loops.

## Linux Serial Permissions

If the application cannot open a Linux serial device, add the current user to
the `dialout` group:

```bash
sudo usermod -aG dialout "$USER"
```

Log out and back in before retrying.

Find likely serial devices with:

```bash
ls /dev/ttyACM* /dev/ttyUSB* 2>/dev/null
```

## Jetson Orin Nano

Build directly on the Jetson Orin Nano. A desktop WSL build is normally an
`x86_64` binary, while the Jetson uses ARM64 (`aarch64`). Copying an `x86_64`
binary to the Jetson produces an `Exec format error`.

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build git

git clone <repository-url>
cd mesh_net

cmake --preset linux-release
cmake --build --preset build-linux-release
ctest --test-dir out/build/Linux/linux-release --output-on-failure
```

Confirm the target architecture:

```bash
file out/build/Linux/linux-release/mesh_net
```

The output should report ARM `aarch64` on Jetson.

## Project Layout

```text
include/mesh_comm/          Public static-library headers
src/                        Serial transport, protocol code, and executables
tests/                      Codec and protocol regression tests
docs/COMMUNICATION_FLOW.md  ASCII communication-flow and thread-model diagrams
ICD.md                      Application payload and TAK CoT mapping
CMakePresets.json           Windows and Linux Ninja build presets
```

## References

- [Meshtastic encryption](https://meshtastic.org/docs/overview/encryption/)
- [Meshtastic channel configuration](https://meshtastic.org/docs/configuration/radio/channels/)
- [Meshtastic LoRa configuration](https://meshtastic.org/docs/configuration/radio/lora/)
- [Meshtastic Python CLI](https://github.com/meshtastic/python)
