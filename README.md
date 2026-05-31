# Mesh Comm

Mesh Comm is a lightweight C++20 console application and static library for
sending data through a USB-connected Muzi Works Base DUO running Meshtastic
firmware.

The application supports:

- Private group communication by default
- Optional public Meshtastic communication selected with `/public`
- GeoChat text messages over Meshtastic `TEXT_MESSAGE_APP` port `1`
- Asynchronous reception while the user types in the console
- Windows and Linux serial devices
- Multiple concurrent instances when each instance selects a different Base DUO

Python is not a runtime dependency. The application talks directly to the
Meshtastic USB serial device API using a small native C++ protobuf wire codec.
The official Meshtastic Python CLI is only used to provision and diagnose radios.

See [docs/COMMUNICATION_FLOW.md](docs/COMMUNICATION_FLOW.md) for an ASCII block
diagram of the USB, protocol, encryption, LoRa, and receive-thread paths.

## Hardware Setup

1. Attach a suitable antenna before transmitting.
2. Connect the Muzi Works Base DUO with a USB data cable.
3. Confirm that the device appears as a serial device:
   - Windows example: `COM4`
   - Linux example: `/dev/ttyACM0`
4. Provision the radio using the Meshtastic CLI instructions below.

The development radios were validated with Muzi Works `muzi-base` Meshtastic
firmware `2.7.15.42e56ae92`.

## Channel Layout

Each authorized DUO must use this messaging-channel layout:

| Index | Role | Name | Purpose |
| --- | --- | --- | --- |
| `0` | Primary | Default `LongFast` | Optional public Meshtastic communication |
| `1` | Secondary | `mesh-net` | Private group communication |

The application starts on private channel `1`. Nearby radios may receive or
relay the encrypted radio packet, but only DUOs provisioned with the private
channel PSK can decrypt its payload.

Enter `/public` to send on public channel `0`. Enter `/private` to return to the
encrypted group channel. Public mode is intentionally not private.

## Meshtastic CLI

The official Meshtastic Python CLI is used when adding or diagnosing a DUO. It
is not needed while running `mesh_net`.

### Install The CLI

Create a reusable environment on Windows PowerShell:

```powershell
C:
cd C:\Users\Owner\source
mkdir Dependencies -Force
python -m venv C:\Users\Owner\source\Dependencies\meshtastic-venv
C:\Users\Owner\source\Dependencies\meshtastic-venv\Scripts\Activate.ps1
python -m pip install --upgrade pip
python -m pip install meshtastic dotmap
```

For later Windows sessions, activate the installed CLI with:

```powershell
C:\Users\Owner\source\Dependencies\meshtastic-venv\Scripts\Activate.ps1
```

On Linux, create an environment in a persistent dependency directory:

```bash
mkdir -p ~/source/Dependencies
python3 -m venv ~/source/Dependencies/meshtastic-venv
source ~/source/Dependencies/meshtastic-venv/bin/activate
python -m pip install --upgrade pip
python -m pip install meshtastic dotmap
```

### Provision A New DUO

Replace `COM7` with the new Windows COM port. On Linux, use a path such as
`/dev/ttyACM0`. Replace `<PRIVATE_CHANNEL_PSK>` with the Base64 PSK supplied
privately by the project owner. Do not commit that secret to the repository.

Set the legal region, the standard `LONG_FAST` modem preset, and the recommended
three-hop limit:

```powershell
meshtastic --port COM7 --set lora.region US --set lora.modem_preset LONG_FAST --set lora.hop_limit 3
```

`LONG_FAST` is Meshtastic's default radio modem preset. It provides a practical
balance between range and transmission time. Radios must use matching region
and modem settings to communicate.

Keep public channel `0`, disable its MQTT gateway forwarding, and disable
automatic built-in location sharing on that public channel:

```powershell
meshtastic --port COM7 --ch-set psk default --ch-set uplink_enabled false --ch-set downlink_enabled false --ch-set module_settings.position_precision 0 --ch-index 0
```

Add the private secondary channel:

```powershell
meshtastic --port COM7 --ch-add mesh-net
```

Load the shared AES-256 PSK and keep MQTT forwarding disabled:

```powershell
meshtastic --port COM7 --ch-set name mesh-net --ch-set psk "base64:<PRIVATE_CHANNEL_PSK>" --ch-set uplink_enabled false --ch-set downlink_enabled false --ch-index 1
```

Inspect the completed configuration:

```powershell
meshtastic --port COM7 --info
```

If channel `1` already exists, skip `--ch-add mesh-net` and apply the
`--ch-index 1` command directly.

### Existing Development DUOs

The same provisioning commands apply to the development DUOs by replacing
`COM7` with `COM4` or `COM6`:

```powershell
meshtastic --port COM4 --set lora.region US --set lora.modem_preset LONG_FAST --set lora.hop_limit 3
meshtastic --port COM6 --set lora.region US --set lora.modem_preset LONG_FAST --set lora.hop_limit 3
meshtastic --port COM4 --info
meshtastic --port COM6 --info
```

### CLI Command Reference

These are the Meshtastic CLI operations used during project setup and
diagnostics:

```powershell
# Inspect firmware, LoRa configuration, and channels
meshtastic --port COM4 --info

# Select the legally correct region for operation in the United States
meshtastic --port COM4 --set lora.region US

# Select Meshtastic's default range/speed modem preset
meshtastic --port COM4 --set lora.modem_preset LONG_FAST

# Keep the recommended maximum relay count
meshtastic --port COM4 --set lora.hop_limit 3

# Add a named secondary messaging channel
meshtastic --port COM4 --ch-add mesh-net

# Set a secure shared private-channel key
meshtastic --port COM4 --ch-set psk "base64:<PRIVATE_CHANNEL_PSK>" --ch-index 1

# Explicitly disable channel forwarding through MQTT gateways
meshtastic --port COM4 --ch-set uplink_enabled false --ch-set downlink_enabled false --ch-index 1

# Restore the standard public channel key when required
meshtastic --port COM4 --ch-set psk default --ch-index 0

# Run the official stress test against all connected Meshtastic devices
meshtastic --test
```

The value `default` intentionally selects Meshtastic's publicly known default
key. Never use it for confidential traffic. To create a different private
deployment PSK on one radio, the CLI can generate a secure random key:

```powershell
meshtastic --port COM4 --ch-set psk random --ch-index 1
meshtastic --port COM4 --info
```

Copy the generated single-channel Base64 PSK from `--info` to the other
authorized DUOs using the `base64:<PRIVATE_CHANNEL_PSK>` form.

## Build

### Windows

Install Visual Studio with the C++ toolchain, CMake, and Ninja. Open a Visual
Studio x64 Native Tools command prompt from the repository root:

```powershell
cmake --preset windows-debug
cmake --build --preset build-windows-debug
ctest --preset test-windows-debug
```

Build the release executable:

```powershell
cmake --preset windows-release
cmake --build --preset build-windows-release
ctest --test-dir out\build\Windows\windows-release --output-on-failure
```

The Windows release executable is:

```text
out\build\Windows\windows-release\mesh_net.exe
```

### Linux

Install the required tools:

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build
```

Build and test:

```bash
cmake --preset linux-debug
cmake --build --preset build-linux-debug
ctest --preset test-linux-debug
```

Build the release executable:

```bash
cmake --preset linux-release
cmake --build --preset build-linux-release
ctest --test-dir out/build/Linux/linux-release --output-on-failure
```

The Linux release executable is:

```text
out/build/Linux/linux-release/mesh_net
```

## Run

Start the executable:

```powershell
.\out\build\Windows\windows-release\mesh_net.exe
```

```bash
./out/build/Linux/linux-release/mesh_net
```

The program asks which serial device to open:

```text
COM port [COM4]:
```

or:

```text
Serial device [/dev/ttyACM0]:
```

Press Enter to accept the offered default. If the selected device is busy or
unavailable, the application reports the error and asks again. This allows a
second instance to select another connected Base DUO.

The console prompt identifies the active outgoing channel:

```text
[private ch1] >
```

Normal text is transmitted as GeoChat. Available commands:

```text
/private
/public
/geo <tId> <type> <pred> <lon> <lat> <hae>
/quit
```

## Linux Serial Permissions

If the application cannot open the Linux serial device, add the current user to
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

Build Mesh Comm directly on the Jetson Orin Nano. A desktop WSL executable is
normally an `x86_64` binary, while the Jetson uses ARM64 (`aarch64`). Copying an
`x86_64` executable to the Jetson causes an `Exec format error`.

```bash
sudo apt update
sudo apt install -y build-essential cmake ninja-build git
git clone <repository-url>
cd mesh_net
cmake --preset linux-release
cmake --build --preset build-linux-release
ctest --test-dir out/build/Linux/linux-release --output-on-failure
./out/build/Linux/linux-release/mesh_net
```

Confirm the architecture:

```bash
file out/build/Linux/linux-release/mesh_net
```

The output should report ARM `aarch64`.

## Project Layout

```text
include/mesh_comm/       Public static-library headers
src/                     Serial transport, Meshtastic protocol, and console app
tests/                   Codec and protocol regression tests
docs/COMMUNICATION_FLOW.md  ASCII communication-flow and thread-model diagrams
ICD.txt                  Application payload definition
Requirements.txt         Requirements, workflow, and bench record
CMakePresets.json        Windows and Linux Ninja build presets
```

## Bench Validation

The following paths were tested with two Base DUOs connected as `COM4` and
`COM6`:

- Official Meshtastic CLI multi-radio test: `10/10` transmissions passed
- Bidirectional GeoChat between two concurrent Mesh Comm processes
- Second-process retry after initially selecting a busy serial port
- Windows debug and release builds
- Linux debug and release builds under Ubuntu WSL

## References

- [Meshtastic encryption](https://meshtastic.org/docs/overview/encryption/)
- [Meshtastic channel configuration](https://meshtastic.org/docs/configuration/radio/channels/)
- [Meshtastic LoRa configuration](https://meshtastic.org/docs/configuration/radio/lora/)
- [Meshtastic configuration tips](https://meshtastic.org/docs/configuration/tips/)
- [Meshtastic Python CLI](https://github.com/meshtastic/python)
