# Building the firmware on Linux with Wine

The firmware can only be compiled with **IAR Embedded Workbench for 8051** (EW8051) and **TI Z-Stack 3.0.2**.
Both are Windows programs. `tools/build-with-wine.sh` installs them into their own Wine prefix and builds the
firmware from the command line, without opening the IAR IDE.

Tested on Linux with EW8051 10.40.1 (evaluation licence) and Z-Stack 3.0.2.

## 1. Install the Linux packages

| Package | What for |
|---|---|
| `wine` (version 8 or newer) | runs IAR and the Z-Stack installer |
| `git` | clones this repository with its submodules |
| `7zip` (older distributions: `p7zip-full`) | unpacks the IAR installer package (see step 3) |
| `curl` or `wget`, and `unzip` | download a small Windows Python for the build |

Debian/Ubuntu:

```
sudo apt install wine git 7zip curl unzip
```

## 2. Download the two installers

Both need a free account. Neither may be redistributed, so they are not part of this repository.

| Installer | Where | Notes |
|---|---|---|
| IAR Embedded Workbench for 8051 | [iar.com](https://www.iar.com/), product "IAR Embedded Workbench for 8051" | An evaluation licence works. File name like `EW8051-10401-Autorun.exe`. TI tested Z-Stack 3.0.2 with 10.20.1, newer 10.x versions work (10.40.1 tested). |
| TI Z-Stack 3.0.2 | [ti.com/tool/Z-STACK](https://www.ti.com/tool/Z-STACK), entry "Z-STACK-3.0.2" | Needs a myTI account and an export-control declaration (approved automatically within about a minute). |

## 3. Set up IAR and Z-Stack (once)

```
tools/build-with-wine.sh setup /path/to/EW8051-10401-Autorun.exe "/path/to/Z-Stack 3.0.2.exe"
```

Quote paths that contain spaces. The script creates the Wine prefix `~/.wine-iar` and leaves your normal Wine
setup alone. It then goes through three steps. Each one opens a Windows installer or program; finish it, then
press Enter in the terminal to continue:

1. **IAR installer**: keep the default installation folder.
   IAR's download is a start menu drawn as HTML. Under Wine it shows only a white window, so the script unpacks
   the package with 7z and starts the real installer directly. Without 7z it installs Wine's HTML renderer
   (Gecko) instead; then pick the entry that installs IAR Embedded Workbench in the menu.
2. **Licence**: answer `y` to start the IAR License Manager and activate your licence or evaluation licence.
   If online activation fails under Wine, use the offline activation (file exchange) option.
3. **Z-Stack installer**: keep the default folder `C:\Texas Instruments\Z-Stack 3.0.2`.

`setup` can be run again at any time: steps that are already done are skipped.

## 4. Build

```
tools/build-with-wine.sh build                        # branch master, configuration DIYRuZ_Flower
tools/build-with-wine.sh build <branch> <configuration>
```

What happens:

1. The script clones this repository from GitHub, with submodules, to
   `~/.wine-iar/drive_c/Texas Instruments/Z-Stack 3.0.2/Projects/zstack/HomeAutomation/flower`.
   The project file only works at that place inside the Z-Stack tree. Later builds update this clone.
   **It builds what is on GitHub, not your local checkout**: push your changes first, or point `REPO_URL` at
   your own repository (see below).
2. On the first build it installs a small Windows Python (python.org's embeddable package, `C:\python-embed`).
   The project's pre-build step runs `ver.py` with it to write the build date into `Source/version.c`.
3. `IarBuild.exe` builds the configuration and writes the log to `build-<configuration>.log` in the clone.

On success it prints the path of the firmware:

```
== OK: /home/<you>/.wine-iar/drive_c/Texas Instruments/Z-Stack 3.0.2/Projects/zstack/HomeAutomation/flower/firmwares/DIYRuZ_Flower-3.0.0.hex
```

The file name contains the firmware version (`APP_VERSION_STRING` in `Source/version.h`):

| Built commit | File name |
|---|---|
| the release tag of that version (e.g. tag `3.0.0`) | `DIYRuZ_Flower-3.0.0.hex` |
| any other commit | `DIYRuZ_Flower-3.0.0-dev-g<commit>.hex`, so a test build cannot be mistaken for the release |
| an old version without `APP_VERSION_STRING` | `DIYRuZ_Flower-g<commit>.hex` |

IAR's own output `firmwares/DIYRuZ_Flower.hex` is overwritten by every build; the versioned copies stay.

Configurations in `CC2530DB/GenericApp.ewp`: `DIYRuZ_Flower` (the sensor) and `CHDTECH_DEV`.

### Settings

Set these as environment variables in front of the command, e.g. `REPO_URL=https://github.com/you/flower.git tools/build-with-wine.sh build`:

| Variable | Default | Meaning |
|---|---|---|
| `REPO_URL` | `https://github.com/linuxrrze/flower.git` | repository to clone and build |
| `WINEPREFIX` | `~/.wine-iar` | Wine prefix for IAR and Z-Stack |
| `PYTHON_EMBED_VERSION` | `3.12.8` | version of the Windows Python for `ver.py` |
| `WINEDEBUG` | `-all` | Wine debug output (set e.g. `WINEDEBUG=` to see Wine's messages) |

## 5. Flash

With a CC Debugger (or a CC2531 stick or Arduino set up as a flasher) on the sensor's programming pins:

```
cc-tool -e -w DIYRuZ_Flower-3.0.0.hex
```

`-e` erases the chip first. On Windows, TI's SmartRF Flash Programmer does the same. After flashing a firmware
with Zigbee 3.0 for the first time, pair the sensor again (see "How to join" in the README).

## Troubleshooting

| Message | Cause and fix |
|---|---|
| The IAR installer shows only a white window | The HTML start menu needs Wine Gecko. Install 7z and run `setup` again (it unpacks the real installer), or let the script install Gecko. |
| `IarBuild.exe not found` | IAR is not installed in the prefix. Run `setup` again. |
| `Could not launch the tool Python.exe` | Old script version without the Windows Python step. Update the repository. |
| `Undefined external "?B"` / `"?IE"` | EW8051 10.30 and newer expect these labels; TI's linker file (made for 10.20) lacks them. Fixed in `CC2530DB/GenericApp.ewp` (linker "defined symbols" `?B=0xF0`, `?IE=0xA8`). Seen only with an older checkout. |
| A licence error from IarBuild | The licence is not activated. Run `setup` again and answer `y` at the licence step. |
| `error: unknown command ...` | The first argument must be `setup` or `build`. |

These linker warnings are expected and harmless. They come from TI's precompiled Z-Stack libraries:

```
Warning[w6]: Type conflict for external/entry "GetBindingTableEntry", in module APS against external/entry in module BindingTable; ...
```

The compiler warning `incompatible redefinition of macro "INP"` (from `zstack-lib/utils.h`) is harmless as well.

## Tool versions of the tested build

| Tool | Version |
|---|---|
| IAR C/C++ Compiler for 8051 (`icc8051.exe`) | V10.40.1.7397 |
| IAR Universal Linker (`xlink.exe`) | V6.6.2.104 |
| IAR Command Line Build Utility (`IarBuild.exe`) | V8.3.4.6127 |
| TI Z-Stack | 3.0.2 |
| Windows Python (embeddable) | 3.12.8 |
| Bosch BME280 SensorAPI (submodule `BME280_driver`) | v3.5.1 |
| zstack-lib (submodule) | [linuxrrze/zstack-lib](https://github.com/linuxrrze/zstack-lib) `f451fd3` |
