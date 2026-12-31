# SmartDisplay

Best way to stream! You stream monitor under your cursor but you can toggle make stuff with terminal like blur, change audio, pin monitors and much more!

## Install

With Git installed, run

```sh
git clone https://github.com/Zerko-Git/SmartDisplay.git && ./SmartDisplay/setup.sh
```

Log out and back in once, then choose **SmartDisplay** when sharing your screen.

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

Edit [the config](config.example) at `~/.config/smartdisplay/config` to change resolution, FPS and transitions. Restart the stream after changing resolution or FPS.

Leave `size` and `fps` commented out to use the quality settings in your streaming app for the broadcast. SmartDisplay supplies a 1920×1080 source at up to 60 FPS by default.

Use `true` for on and `false` for off. Start a line with `;` to disable it. Under `[commands]`, put one shell command per line. Each runs independently when sharing starts. Only add commands you trust.

```ini
[quality]
; size = 1920x1080
; fps = 60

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


### It was tested on CachyOS, hyprland 0.57.2, if you have issues with other distros or environments - let me know!
