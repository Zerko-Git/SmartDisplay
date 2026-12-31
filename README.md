# SmartDisplay

Share the monitor under your cursor on **Hyprland**. Move to another screen and the stream follows. Pin one monitor to keep the others private.

## Install

With Git installed, run

```sh
git clone https://github.com/Zerko-Git/SmartDisplay.git && ./SmartDisplay/setup.sh
```

On Arch Linux and CachyOS, the installer handles missing dependencies automatically. Log out and back in once, then choose **SmartDisplay** when sharing your screen.

For desktop sound, select **Smart Display Audio** as a separate audio input. It picks up everything you hear, including calls and notifications.

## Commands

| Command | Result |
| --- | --- |
| `smartdisplay blur 50` | Set blur from 0 to 100 |
| `smartdisplay blur 50 [gaussian \| motion \| radial \| box]` | Choose one blur effect after the strength |
| `smartdisplay pixelate 50` | Set pixelation from 0 to 100 |
| `smartdisplay clear` | Clear effects |
| `smartdisplay pin` | Pin the monitor under the pointer or release it |
| `smartdisplay unpin` | Follow the pointer again |
| `smartdisplay pin-status` | Show the pinned monitor or auto |
| `smartdisplay audio on` | Enable Smart Display Audio |
| `smartdisplay audio off` | Disable Smart Display Audio |
| `smartdisplay audio 50` | Set volume from 0 to 100 |
| `smartdisplay config` | Show the config file path |
| `smartdisplay -h`, `--help`, `help` | Show this help |

## Settings

Edit [the config](config.example) at `~/.config/smartdisplay/config` to change resolution, FPS, cropping and transitions. Restart the stream after changing resolution or FPS.

Use `true` for on and `false` for off. Start a line with `;` to disable it. Under `[commands]`, put one shell command per line. Each runs independently when sharing starts. Only add commands you trust.

```ini
[animation]
animate = true
transition = slide
duration = 200

[commands]
; Run once when sharing starts
; smartdisplay blur 50 gaussian
; smartdisplay pixelate 25
; smartdisplay audio 80
```

The installer imports your old JSON settings once and keeps the original file as a backup.

## Update or uninstall

Run these from the SmartDisplay folder

| Action | Command |
| --- | --- |
| Update | `git pull --ff-only && ./setup.sh` |
| Uninstall | `./install.sh --uninstall` |

See [third-party licenses](THIRD_PARTY.md).

## Dependencies

On other distributions, install the equivalent packages before running setup.

```text
gcc pkgconf python tar clang
pugixml wayland wayland-protocols qt6-base libdrm
mesa libepoxy util-linux-libs pipewire pipewire-audio
libpipewire pipewire-pulse wireplumber libpulse hyprlang
hyprutils hyprtoolkit sdbus-cpp json-c xdg-desktop-portal
xdg-desktop-portal-hyprland
```
