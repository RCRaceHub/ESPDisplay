# Set up your PC

Everything runs through one script, `dev.py`. Run `python dev.py` for the list of commands. If Windows can't find `python`, use `py`. On macOS and Linux, use `python3`.

## Install once

On Ubuntu or Debian, first run `sudo apt install python3-venv git`.

1. Install [Python](https://www.python.org/downloads/) 3.10 to 3.14, ticking **Add Python to PATH**, and [Git](https://git-scm.com/downloads).
2. In PowerShell or a terminal:

    ```
    git clone https://github.com/RCRaceHub/ESPDisplay
    cd ESPDisplay
    python dev.py setup
    ```

This puts the build tool in the folder's own `.venv`, and the ESP32 compiler and libraries in your user folder. It is a large download, so allow several minutes the first time.

!!! tip "If Windows says a path is too long"
    Clone to a short folder such as `C:\src`, and turn on Windows [long paths](https://learn.microsoft.com/windows/win32/fileio/maximum-file-path-limitation).

!!! tip "Which Python"
    The automatic build uses 3.13. On Windows, 3.15 can't install one of the ESP32 tools yet, as there is no ready-made version of `littlefs-python` for it.

## Build and deploy

Plug the board in, then:

```
python dev.py deploy
```

It compiles, sends the firmware to the board and shows the board's messages. Ctrl+C stops the messages, not the board. Settings saved on the board are kept.

| Command | |
|---|---|
| `python dev.py build` | Only compile. It also makes the file for [updating from a memory card](../manual/updating.md) |
| `python dev.py monitor` | Only show the board's messages |
| `python dev.py ports` | List the USB ports |
| `python dev.py deploy --port COM5` | Use a particular port |
| `python dev.py erase` | Wipe the board, including saved WiFi and profiles |

### If it doesn't connect

- **No port appears:** the cable may be charge-only, or Windows may need the driver for the board's USB chip, usually the [CH340](https://www.wch-ic.com/downloads/CH341SER_EXE.html).
- **"Failed to connect":** hold the board's **BOOT** button while it says Connecting. Close anything else using the port.

## VS Code

Optional. Open the folder and accept the suggested [pioarduino](https://marketplace.visualstudio.com/items?itemName=pioarduino.pioarduino-ide) extension.

## Extras for the simulator and tests

Building and deploying needs nothing more. The [simulator](simulator.md), [tests](testing.md) and screen pictures also need a C++ compiler.

**Windows:** they run inside WSL. Once, in an administrator PowerShell, run `wsl --install` and restart. Then:

```
wsl sudo apt update
wsl sudo apt install -y git make g++ python3 libsdl2-dev libcurl4-openssl-dev
```

**Ubuntu or Debian:** install the same packages with `apt`. macOS hasn't been tried.
