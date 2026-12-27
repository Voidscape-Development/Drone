# Drone

PTZ camera control for OBS Studio: a dock, hotkeys and joystick/gamepad support for pan, tilt, zoom, focus, speed and presets.

## Features

* **PTZ dock** (Docks → Drone PTZ): camera tiles with LIVE / PREVIEW / IDLE tally, 8-way pan/tilt pad with home, zoom and focus rockers, autofocus toggle, one-push focus, pan/tilt and zoom/focus speed sliders, and controller status.
* **Presets**: 9 per camera in the dock by default, adjustable per camera from 1 to 30. Click to recall, press *Save position* then pick a slot to store, right-click to rename. The last recalled preset stays highlighted until the camera is moved.
* **Protocols**: VISCA over IP (Sony UDP framing), raw VISCA over UDP (PTZOptics style), VISCA over TCP, VISCA serial (RS-232/422) and ONVIF.
* **Controller / joystick**: any device SDL3 recognises. Map axes to pan, tilt, zoom or focus (with invert and deadzone) and map buttons and hat directions to actions. A button can run several actions in order (for example select a camera, recall a preset, then switch scene).
* **Button actions**, picked in a dialog with one tab per group: choose what to act on in the list on the left, then what to do with it on the right. Lists are in natural order, and editing an action reopens the dialog on its current choice.
  * *PTZ camera*: recall/save a preset on the selected camera or a specific one, next/previous/specific camera, pan/tilt/zoom/focus, autofocus toggle, one-push AF, speed up/down, home.
  * *OBS*: switch scene, transition preview to program, start/stop streaming, recording and the virtual camera, pause recording, toggle studio mode, save replay, trigger an OBS hotkey.
  * *Source / filter*: show/hide a source in the current scene, mute/unmute, media play/pause/restart/stop, enable/disable a filter (each can toggle or set a fixed state), and any hotkey the source registers (scene item show/hide, push-to-talk, hotkeys plugins add for a source or its filters).
* **OBS hotkeys**: movement, zoom, focus, camera selection, speed, home and preset 1-9 recall appear under Settings → Hotkeys prefixed with `Drone:`.
* **Linked sources**: link a camera to an OBS source so the dock selects that camera when its source is in the current scene (the preview scene in studio mode).
* **Live lock**: movement and preset recall are blocked while the camera's linked source is on program. The dock shows a banner with an *Unlock* override. Lock and scene-follow are set per camera.
* **Connection test**: the camera settings show whether each camera answers, with a *Test connection* button (VISCA serial is write-only, so it reports whether the port opened).
* **Scene presets**: recall a preset automatically when a scene becomes active (when it enters preview in studio mode, so the move happens off air).

## Setup

1. Open the dock from **Docks → Drone PTZ** and click **Settings**.
2. **Cameras** tab: add a camera, pick its protocol and connection details, test the connection, and optionally link an OBS source.
3. **Controller** tab: choose the controller, assign axes (live meters show stick movement) and give each button one or more actions. Pressing a button on the controller highlights its card.
4. **Scene presets** tab: add a scene, then one camera → preset move per camera.

Default ports: 52381 (Sony VISCA over IP), 1259 (raw VISCA UDP), 5678 (VISCA TCP), 80 (ONVIF).

## Notes

* Preset numbers are sent to the camera as shown (preset 1 is VISCA memory 1 / ONVIF preset token `1`).
* ONVIF uses WS-Security digest authentication, which needs the camera clock to be roughly in sync with the PC. The password is stored unencrypted in the OBS plugin configuration (`plugin_config/drone/drone.json`).
* ONVIF has no one-push autofocus command, so that button switches the camera to autofocus instead.
* Gamepad triggers rest at one end of their axis rather than the centre, so sticks are a better fit for zoom and focus.

## Building

Requires OBS Studio 30+ development files, Qt 6 (Widgets, Network, Svg) and CMake 3.28+. SDL3 is fetched and statically linked at configure time.

```sh
cmake --preset ubuntu-x86_64   # or windows-x64 / macos
cmake --build --preset ubuntu-x86_64
```

GitHub Actions builds Windows, macOS and Ubuntu packages for every pull request and for pushes to `master`. Pushing a semantic version tag (e.g. `1.0.0`) creates a draft release.

## License

GPL-2.0-or-later. See [LICENSE](LICENSE).
