# SmartDisplay

A Hyprland screen-sharing source that follows your pointer across monitors. Pick **SmartDisplay** once in the system screen chooser, then move between displays or pin one from the terminal. No shell extensions or keyboard shortcuts are required.

**Privacy:** any display you move the pointer onto may become visible to viewers. Pin the intended display before sharing sensitive content. Pinning is a viewing preference, not a security boundary. Stop sharing in the calling application.

## Install

Run this in your Hyprland session with Git installed

```sh
git clone https://github.com/Zerko-Git/SmartDisplay.git && ./SmartDisplay/setup.sh
```

On Arch Linux and CachyOS, setup asks pacman for missing dependencies. On other distributions, install the [build dependencies](#build-and-install) first. Setup builds the portal, installs a user override and enables the desktop audio source. Log out and back in after the first install.

To update, run `git pull --ff-only && ./setup.sh` inside the project folder.

## Commands

| Command | Result |
| --- | --- |
| `smartdisplay blur 50` | Set blur from 0 to 100 |
| `smartdisplay blur 50 gaussian` | Set Gaussian blur from 0 to 100 |
| `smartdisplay blur 50 motion` | Set motion blur from 0 to 100 |
| `smartdisplay blur 50 radial` | Set radial blur from 0 to 100 |
| `smartdisplay blur 50 box` | Set box blur from 0 to 100 |
| `smartdisplay pixelate 50` | Set pixelation from 0 to 100 |
| `smartdisplay clear` | Clear effects |
| `smartdisplay pin` | Pin the monitor under the pointer or release it |
| `smartdisplay unpin` | Follow the pointer again |
| `smartdisplay pin-status` | Show the pinned monitor or auto |
| `smartdisplay audio on` | Enable Smart Display Audio |
| `smartdisplay audio off` | Disable Smart Display Audio |
| `smartdisplay audio 50` | Set volume from 0 to 100 |
| `smartdisplay audio apply` | Reload audio settings |
| `smartdisplay config` | Show the config file path |
| `smartdisplay -h` | Show this help |
| `smartdisplay --help` | Show this help |
| `smartdisplay help` | Show this help |

No keys are bound by the installer. Selection is shared by streams in your session and resets when the runtime directory is cleared.

Effects stack and persist across sessions. Changes normally appear within 280 ms. Blur keeps the last style you chose. Hide sensitive content before sharing, since filters cannot guarantee privacy.

## Desktop audio

Select **Smart Display Audio** as an audio input in your app. This stereo source carries everything playing on the selected output, including notifications and other participants’ voices. Use headphones and a separate output for calls to avoid echo. The screen picker supplies video only. In an app with one input, selecting this source replaces your microphone in that app. The installer leaves your default microphone alone.

The user service makes this input available at login, even outside a screen share. Stop using it in the app when you finish. Run `smartdisplay audio off` to remove it or `smartdisplay audio on` to restore it. Use `smartdisplay audio 75` to change the volume.

## Build and install

For a Hyprland Wayland session with PipeWire, a user systemd instance, and the Hyprland portal registered as the screencast backend. Keep the system portal package installed for D-Bus activation and portal metadata. The user override replaces its executable for **all** portal calls, including regular sharing.

Runtime also requires `pw-loopback`, `pactl` and WirePlumber.

Build tools: Bash, Python 3, GNU coreutils, tar, GCC with C++23, pkg-config, clang-format, Wayland scanner, pugixml, Wayland protocols and Qt 6.8+.
Development libraries: PipeWire/SPA, Wayland client, libdrm, GBM, epoxy, UUID, Qt Core and Network, hyprlang, hyprutils, hyprtoolkit, sdbus-c++, json-c. The scanner, Hyprland protocols and portal sources are bundled. Build without sudo.

```sh
python3 -m unittest discover tests
./build.sh
./install.sh
```

Add `~/.local/bin` to PATH. Log out and back in when convenient. Installation does not restart the portal or interrupt active streams. In Discord or a browser, choose the system screen picker, then **Monitors → SmartDisplay → Share**. Apps that bypass the desktop portal will not show the source.

## Configuration

Edit `~/.config/smartdisplay/config.json`. The installer preserves existing settings. See [config.example.json](config.example.json) for the full structure under `display`.

| Key | Meaning |
| --- | --- |
| smartEnabled | Enable the picker entry. Turning it off ends SmartDisplay streams. |
| smartSize | Even WIDTHxHEIGHT from 320x180 up to 4096 per side, at most 4096 × 2160 pixels total |
| transition | slide, fade, wipe or none |
| smartFps | 15–120 frames per second |
| smartCrop | Crop to fill instead of fitting the whole display |
| smartAnimate | Animate changes between outputs |
| smartDuration, smartDelay | Transition length and switching delay in milliseconds, 0–1000 |
| smartCursor | Include the cursor when requested by the client |

Under `audio`, set `enabled`, `volume` (0–100), `delayMs` (0–2000) and `output` (use `default` or a sink name from `pactl list short sinks`). Run `smartdisplay audio apply` after editing audio settings. This recreates the input, so you may need to select it again.

Lines starting with `#` in `onStart` are disabled. Remove the `#` inside the quotes to enable an example. Add it back to disable the command again.

The top-level `onStart` list runs once when a client starts consuming a new SmartDisplay stream. Each entry launches independently through `/bin/sh` in your home directory. Only add commands you trust. To run steps in sequence, put them in the same string.

```json
"onStart": [
  "notify-send 'SmartDisplay is live'",
  "# smartdisplay blur 40 gaussian"
]
```

Start a new stream to apply resolution or FPS changes. Rebuild and reinstall after incompatible Hyprland library updates. Inspect the active backend with `systemctl --user show xdg-desktop-portal-hyprland.service -p ExecStart`.

## Removal

Run `./install.sh --uninstall` and log out and back in. This removes the managed user override, CLI and binaries. Settings and unrelated overrides are preserved.

## Sources

The portal patch adds a picker entry and starts a separate PipeWire worker. See [third-party sources](THIRD_PARTY.md) for bundled versions and license texts. No license for the original project code has been selected yet.
