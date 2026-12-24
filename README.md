# Drone

PTZ camera control for OBS Studio: a dock, hotkeys and joystick/gamepad support for pan, tilt, zoom, focus, speed and presets.

## Features

* **PTZ dock** (Docks → Drone PTZ): camera selector, 8-way pan/tilt pad with home, zoom, focus near/far, autofocus toggle, one-push autofocus, pan/tilt and zoom/focus speed sliders.
* **Presets**: 12 per camera. Click to recall, tick *Save to preset...* then click to store, right-click to rename.
* **Protocols**: VISCA over IP (Sony UDP framing), raw VISCA over UDP (PTZOptics style), VISCA over TCP, VISCA serial (RS-232/422) and ONVIF.
* **Controller / joystick**: any device SDL3 recognises. Map axes to pan, tilt, zoom or focus (with invert and deadzone) and map buttons and hat directions to actions.
* **Button actions**: recall/save preset, next/previous/specific camera, pan/tilt/zoom/focus, autofocus toggle, one-push AF, speed up/down, home, switch scene, transition preview to program, trigger any OBS hotkey.
* **OBS hotkeys**: movement, zoom, focus, camera selection, speed, home and preset 1-9 recall appear under Settings → Hotkeys prefixed with `Drone:`.
* **Linked sources**: link a camera to an OBS source so the dock selects that camera when its source is in the current scene (the preview scene in studio mode).
* **Live lock**: movement and preset recall are blocked while the camera's linked source is on program. The dock shows `LIVE` and an *Unlock* override.
* **Scene presets**: recall a preset automatically when a scene becomes active (when it enters preview in studio mode, so the move happens off air).

## Setup

1. Open the dock from **Docks → Drone PTZ** and click **Settings**.
2. **Cameras** tab: add a camera, pick its protocol and connection details, and optionally its linked OBS source.
3. **Controller** tab: choose the controller, assign axes and buttons. Pressing a button on the controller highlights its row.
4. **Scene presets** tab: add scene → camera → preset rows.

Default ports: 52381 (Sony VISCA over IP), 1259 (raw VISCA UDP), 5678 (VISCA TCP), 80 (ONVIF).

## Notes

* Preset numbers are sent to the camera as shown (preset 1 is VISCA memory 1 / ONVIF preset token `1`).
* ONVIF uses WS-Security digest authentication, which needs the camera clock to be roughly in sync with the PC. The password is stored unencrypted in the OBS plugin configuration (`plugin_config/drone/drone.json`).
* ONVIF has no one-push autofocus command, so that button switches the camera to autofocus instead.
* Gamepad triggers rest at one end of their axis rather than the centre, so sticks are a better fit for zoom and focus.

## Building

Requires OBS Studio 30+ development files, Qt 6 and CMake 3.28+. SDL3 is fetched and statically linked at configure time.

```sh
cmake --preset ubuntu-x86_64   # or windows-x64 / macos
cmake --build --preset ubuntu-x86_64
```

GitHub Actions builds Windows, macOS and Ubuntu packages for every pull request and for pushes to `master`. Pushing a semantic version tag (e.g. `1.0.0`) creates a draft release.

## License

GPL-2.0-or-later. See [LICENSE](LICENSE).
