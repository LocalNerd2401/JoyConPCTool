# Joy Con HUB - project rules for Claude Code

Artem leads this project. He's a designer, not a programmer: he tests on real hardware, reports what feels wrong and asks questions. Claude writes the code.

## Delivering code
- When a function changes or a file gets a major upgrade, give the **full reworked file**, not a diff.
- With several classes, give the header first, then the .cpp, for each class.
- Explain *why* a change fixes what he reported, in plain terms.

## Architecture (binding)
- **`core/` (JoyConCore) never includes SDL, ImGui or Unreal headers.** It depends only on hidapi, the OS Bluetooth API (Milestone 2) and the header-only GamepadMotionHelpers. The UE plugin (Milestone 3) wraps this library unchanged.
- **`app/` is presentation only.** Any logic a game would also need (pointer math, shake detection, calibration) belongs in core. `Pointer.h` is in core for this reason.
- **Single authority:** each `Device` owns one I/O thread, and that thread is the only code that touches the controller handle and writes `JoyState`. Everything else reads snapshots via `GetState()` and makes requests via setters (`SetRumble`, `SetPlayerLights`, ...), which the I/O thread applies.
- **Derive, don't store:** the absolute pointer is recomputed every frame from orientation plus the recenter reference. Mouse-sensor values are cumulative counters, and consumers take deltas between snapshots. Player-LED assignment comes from the device count.
- Every backend maps onto the shared `Buttons::` bits and the shared motion frame, so the consumer never branches on controller generation.

- **`capi/` is a thin C wrapper** around `Manager`/`Device`. No controller logic there. Keep `joycon.h` valid C and don't change the order of existing fields.
- **Releases:** `.github/workflows/build.yml` builds Windows + Linux and publishes `latest.txt`, which `app/Updater` reads. The asset names `JoyConHub.exe`, `JoyConHub-linux` and `latest.txt` must never change, or installed copies stop updating.
- **Problem reports:** `app/Reporter` writes them and holds the settings, `app/CrashCatcher` adds crashes. The core reports events with `LogEvent` (`Log.h`). Keep names and Bluetooth addresses out of them. `JoyConHub.pdb` from the same release turns crash addresses into function names.
- **Joy-Con 2 has one backend per system:** `JoyCon2Link{Windows,Linux}.cpp` (moves bytes) and `JoyCon2Scanner{Windows,Linux}.cpp` (finds controllers). `JoyCon2Device` is shared, so fix controller behavior there.
- **Linux:** Joy-Con 1 uses hidraw. Joy-Con 2 uses its own ATT socket, because bluetoothd's GATT client stalls: the controller never answers its secondary service discovery. Don't move it to BlueZ's GATT D-Bus API. Never search nonstop while a controller is connected: it can cut the controller off. Untested on a real Linux PC, only against a simulated controller.

## Motion frame (all backends)
GamepadMotionHelpers / JoyShockLibrary convention: X = right, Y = up (out of the face buttons), Z = toward the player. A single Joy-Con uses the frame it has when attached to a grip, so held upright like a Wii Remote it points along **-Z** with **+Y** up. Gyro in deg/s, accel in g. Gravity is about (0,-1,0) when flat.

## Milestones
1. **Joy-Con 1 / Pro Controller 1 over HID (done, untested on hardware).** Work through the checklist in README.md with Artem and fix what he reports. Unverified assumptions: per-side axis signs (taken from JoyShockLibrary), IMU sample order within a report, low-amplitude rumble encoding (approximated below 0.12).
2. **Joy-Con 2 / Pro Controller 2 over Bluetooth LE (Windows) (written, untested on hardware).** `core/src/JoyCon2{Scanner,Link,Device,Protocol}`. Nintendo's pairing (`0x15`) is deliberately skipped: input works without it and it would write this PC into the controller's memory, so SYNC is held for every connection. Unverified: mouse axis directions, rumble frequency units, charging flag. Original brief: add `core/src/JoyCon2Device.{h,cpp}` using C++/WinRT (`Windows.Devices.Bluetooth`, `Windows.Devices.Bluetooth.Advertisement`), with its own I/O thread, implementing `Device`. Discovery: BLE advertisements with Nintendo manufacturer ID `0x0553`; product IDs `0x2066` = Joy-Con 2 (R), `0x2067` = Joy-Con 2 (L) (verify Pro Controller 2's). Nintendo's own pairing handshake runs on top of BLE (command `0x15`, four steps). The feature-enable flags must be `0xFF` or the mouse sensor stays off. Reference implementations: joycon2cpp and its forks (joycon2-connector, switch2controllerpc), JoyCon2Mac, the bit-axis-labs "Switch 2 BLE controllers" write-up, and SDL's `SDL_hidapi_switch2.c` for report layouts. The controllers must **not** be paired through Windows Settings; the backend pairs them itself. Fill `MouseX/MouseY`, the `C`/`GL`/`GR` buttons and HD Rumble 2. Consider the magnetometer later to cut yaw drift.
3. **UE 5.8.2 plugin (written, untested on hardware).** `unreal/JoyConInput` wraps JoyConCore as a static library; `unreal/build_plugin.ps1` builds both into `dist/JoyConInput`. `FJoyConInputDevice` turns `JoyState` into Unreal input, `UJoyConSubsystem` is the Blueprint side. Searching runs on its own thread, the only one that may call `Manager::Update`. Test with simulated controllers: see the top of `JoyConInputTest.cpp`. Keep `EnabledByDefault` false, or Blueprint-only games are packaged without the plugin. First consumer: the Mario Galaxy-style prototype in `Documents/Unreal Projects/GalaxyPrototype`, which has its own copy of the plugin: copy `dist/JoyConInput` into its `Plugins` folder after rebuilding. Its self-playing test is `GalaxyTest.cpp`.

## Don't
- Don't enable SDL's joystick, HIDAPI, haptic or sensor subsystems in the app. They would fight JoyConCore for the controllers.
- Don't add a second writer to `JoyState`, or let UI code call hidapi.
- Don't raise `MaxSafeRumbleAmp` without asking.
