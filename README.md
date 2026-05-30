# Mesh Comm

Mesh Comm is a lightweight C++20 console application and static library for
sending data through a USB-connected Muzi Works Base DUO running Meshtastic
firmware.

The application supports:

- GeoChat text messages over Meshtastic `TEXT_MESSAGE_APP` port `1`
- Custom geolocation messages over Meshtastic `PRIVATE_APP` port `256`
- Asynchronous reception while the user types in the console
- Windows and Linux serial devices
- Multiple concurrent application instances when each instance selects a
  different Base DUO

Python is not a runtime dependency. The application talks directly to the
Meshtastic USB serial device API using a small native C++ protobuf wire codec.

## Hardware Setup

1. Attach a suitable antenna before transmitting.
2. Connect the Muzi Works Base DUO with a USB data cable.
3. Confirm that the device appears as a serial device:
   - Windows example: `COM4`
   - Linux example: `/dev/ttyACM0`
4. Configure every radio in the mesh with the same LoRa region, modem preset,
   channel settings, and encryption key.

The two development radios were validated with Muzi Works `muzi-base`
Meshtastic firmware `2.7.15.42e56ae92`.

### Configure The LoRa Region

Meshtastic disables radio transmission when the region is `UNSET`. The official
Meshtastic Python CLI is useful for provisioning and diagnostics, but it is not
needed when running Mesh Comm.

Install the CLI in an isolated environment:

```bash
python3 -m venv .meshtastic-venv
source .meshtastic-venv/bin/activate
python -m pip install --upgrade pip meshtastic
```

On Windows PowerShell, activate the environment with:

```powershell
.meshtastic-venv\Scripts\Activate.ps1
```

Configure a radio for use in the United States:

```bash
meshtastic --port /dev/ttyACM0 --set lora.region US
```

Windows example:

```powershell
meshtastic --port COM4 --set lora.region US
```

Inspect the device configuration:

```bash
meshtastic --port /dev/ttyACM0 --info
```

Use the legally correct region for the deployment location.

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

Normal console text is transmitted as GeoChat. Available commands:

```text
/geo <tId> <type> <pred> <lon> <lat> <hae>
/quit
```

Example:

```text
/geo 4 1 2 -77.0365 38.8977 14.25
```

## Linux Serial Permissions

If the application cannot open the Linux serial device, add the current user
to the `dialout` group:

```bash
sudo usermod -aG dialout "$USER"
```

Log out and back in before retrying.

Find likely serial devices with:

```bash
ls /dev/ttyACM* /dev/ttyUSB* 2>/dev/null
```

## Jetson Orin Nano

Build Mesh Comm directly on the Jetson Orin Nano.

A Linux executable built under an ordinary desktop WSL environment is normally
an `x86_64` binary. The Jetson Orin Nano uses ARM64 (`aarch64`). Copying an
`x86_64` executable to the Jetson causes:

```text
cannot execute binary file: Exec format error
```

Clone the repository on the Jetson and run the Linux release build commands:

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

Confirm that the Jetson-built executable has the correct architecture:

```bash
file out/build/Linux/linux-release/mesh_net
```

The output should report ARM `aarch64`.

## Geolocation Payload

The custom ICD payload is `17` bytes:

| Bytes | Field | Description |
| --- | --- | --- |
| `0` | `tId` | Track ID |
| `1` | `type` | Track type |
| `2` | `pred` | Prediction code |
| `3-6` | `lon` | Little-endian IEEE-754 32-bit longitude |
| `7-10` | `lat` | Little-endian IEEE-754 32-bit latitude |
| `11-12` | reserved | Sent as zero |
| `13-16` | `hae` | Little-endian IEEE-754 32-bit HAE |

The reserved-byte interpretation follows the current [ICD.txt](ICD.txt), which
places `hae` at byte index `13`.

## Project Layout

```text
include/mesh_comm/       Public static-library headers
src/                     Serial transport, Meshtastic protocol, and console app
tests/                   Codec and protocol regression tests
ICD.txt                  Custom geolocation payload definition
Requirements.txt         Requirements, implementation workflow, and bench record
CMakePresets.json        Windows and Linux Ninja build presets
```

## Bench Validation

The following paths were tested with two Base DUOs connected as `COM4` and
`COM6`:

- Official Meshtastic CLI multi-radio test: `10/10` transmissions passed
- Bidirectional GeoChat between two concurrent Mesh Comm processes
- Bidirectional custom geolocation messages with decoded-field verification
- Second-process retry after initially selecting a busy serial port
- Windows debug and release builds
- Linux debug and release builds under Ubuntu WSL

## References

- [Meshtastic documentation](https://meshtastic.org/docs/)
- [Meshtastic protobuf definitions](https://github.com/meshtastic/protobufs)
- [Meshtastic Python CLI](https://github.com/meshtastic/python)
