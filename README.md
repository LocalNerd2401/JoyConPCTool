# Joy Con HUB

An unofficial desktop tester for Nintendo Switch controllers on Windows and Linux: connect your Joy-Cons, check every input, motion sensor, rumble and light. Use it before a game or the Unreal plugin touches them. It's built on **JoyConCore**, a small C++ controller library with no engine dependency. The future UE plugin will wrap the same library, so whatever works here should work in Unreal.

Not affiliated with or endorsed by Nintendo. "Joy-Con" and "Nintendo Switch" are Nintendo trademarks.

## Status

| | Milestone 1 (works) | Milestone 2 (new, needs hardware testing) |
|---|---|---|
| Controllers | Joy-Con (L), Joy-Con (R), Pro Controller over Bluetooth | Joy-Con 2 (L/R), Pro Controller 2 over Bluetooth LE |
| Buttons + sticks | Yes, with factory/user stick calibration from flash | Yes |
| Gyro + accelerometer | Yes, graphs, auto calibration, orientation, shake detection | Yes |
| Pointer test | Absolute (orientation) and relative (player-space gyro) | Same code |
| HD Rumble | Yes, two-band frequency/amplitude, presets | HD Rumble 2 (frequencies are approximate) |
| Player lights | Yes | Yes |
| Factory colors | Yes | Yes |
| Mouse sensor | n/a | Yes (Joy-Con 2 only) |

## Build (Windows)

You need **Visual Studio 2022** with the *Desktop development with C++* workload. It already includes CMake. The first configure downloads SDL3, Dear ImGui, hidapi and GamepadMotionHelpers, so it needs internet and takes a few minutes.

**In Visual Studio:** File > Open > Folder... and pick this folder. Wait for CMake to finish, pick `JoyConHub.exe` as the startup item, then press F5.

**Or from a Developer Command Prompt:**

```
cmake -S . -B build
cmake --build build --config Release
build\app\Release\JoyConHub.exe
```

## Build (Linux)

Install the packages listed in `.github/workflows/build.yml`, then:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

See `linux/README.txt` for controller permissions and a smoother Joy-Con 2 connection.

## Publishing an update

1. Push your changes to GitHub. The repository must be **public**, otherwise the app can't see the updates.
2. On GitHub, open **Actions > Build > Run workflow**, type a version number higher than the last one (like `0.2.0`) and what's new, then press the green button.
3. After about ten minutes the Windows app, the Linux app and the C library are on the Releases page. Everyone with an older download gets a pop-up the next time they start the app.

Only downloads from the Releases page check for updates. Builds from Visual Studio never do.

## C library

`capi/` wraps the same controller code for plain C programs: one header, `joycon.h`, and `joycon.dll` or `libjoycon.so`. Every release includes it ready to use. To build it yourself, add `-DJOYCONHUB_BUILD_C_LIBRARY=ON`.

## Your own app icon

`powershell -ExecutionPolicy Bypass -File app\assets\make_icon.ps1 -Picture my_icon.png`, then build.

## Using it

1. Pair each Joy-Con in Windows Settings > Bluetooth & devices. Hold the sync button on the rail until the lights sweep back and forth. On Windows 11, set *Bluetooth devices discovery* to **Advanced** if they don't show up.
   **Joy-Con 2 / Pro Controller 2: don't pair them in Windows.** Start the HUB and hold SYNC until the lights run. They connect by themselves. Hold SYNC again each time. Windows 11 is recommended, because Windows 10 only gets about 16 reports per second.
2. Start Joy Con HUB. Controllers appear on the left within about a second and light their player LED.
3. **Close Steam, BetterJoy, DS4Windows and similar tools first.** They talk to the same controllers and can switch them into other modes.
4. Put each controller down for 2-3 seconds after it connects. Gyro auto calibration needs a moment of stillness, and you'll see the confidence bar climb.

### Tabs

- **Input:** a picture of the controller in its own factory colors, and every button lights up when pressed. Sticks show calibrated position, raw 12-bit values and a deadzone ring.
- **Motion:** live gyro and accelerometer graphs, a 3D Joy-Con showing orientation (filled face = button side, yellow = pointing axis), and a shake meter for the Galaxy spin.
- **Pointer:** a Wii-style pointer test. Hold the Joy-Con upright like a Wii Remote, aim at the middle of the screen and press **+** or **−** to recenter. Hover the stars to light them. Compare *Absolute* and *Relative* mode.
- **Rumble:** set the high and low bands, then use Hold, Pulse or Continuous, or try the presets. Leaving the tab always stops rumble.
- **Lights:** toggle the four player LEDs.
- **Mouse:** Joy-Con 2 only. Stand it on its rail side and slide it over the table to move the dot.

## First hardware test checklist

These were written from protocol documentation, not tested against a real controller yet. Please report what you see:

- [ ] Each Joy-Con connects, lights its LED, and shows about **66 reports/s**
- [ ] Every button lights the right label (check SL/SR on both Joy-Cons)
- [ ] Sticks rest near 0,0 and reach about ±1 at the edges, with Y up = positive
- [ ] Motion tab: lying flat, gravity reads about (0, −1, 0). Tilting the real Joy-Con tilts the 3D one the **same way** on both L and R
- [ ] The yellow "aim" line points out of the top of the Joy-Con (the end with L/ZL or R/ZR)
- [ ] Pointer: moving right moves the dot right and up moves it up (if not, note which Invert box fixes it, for each Joy-Con)
- [ ] Pointer drift: recenter, hold still for 1 minute, and note how far the dot wandered
- [ ] Rumble: presets feel different from each other, Hold stops immediately on release, and closing the app silences the controller
- [ ] Shake meter: a Galaxy-style flick registers once, not several times

### Joy-Con 2 checklist

- [ ] Holding SYNC connects it, with a soft double click, and its player LED lights
- [ ] Reports per second (Windows 11 should give well over 16)
- [ ] The picture shows the right colors
- [ ] Buttons (including C), sticks, motion and aim direction, same as above
- [ ] Mouse tab: the dot follows the Joy-Con, and up/down and left/right aren't flipped
- [ ] Rumble feels steady and stops right away
- [ ] It still connects to the Switch 2 afterwards

### Linux checklist

The Linux version hasn't been tried on a real Linux PC yet.

- [ ] The app starts, and Joy-Con 1 connects after copying the rules file
- [ ] Joy-Con 2 connects while holding SYNC, with the right colors
- [ ] Reports per second, before and after the change in `linux/README.txt`
- [ ] Buttons, sticks, motion, mouse and rumble work, also with two Joy-Con 2 at once
- [ ] Switching Bluetooth off and on again, then holding SYNC, reconnects it

## Project layout

```
core/   JoyConCore - controller library (hidapi + GamepadMotionHelpers only)
app/    Joy Con HUB - SDL3 window + Dear ImGui test UI
capi/   The controller library for plain C programs
linux/  Controller permissions and instructions for Linux
unreal/ Plugin for Unreal Engine 5.8, see unreal/README.md
```

## Credits

- Protocol research: [dekuNukem/Nintendo_Switch_Reverse_Engineering](https://github.com/dekuNukem/Nintendo_Switch_Reverse_Engineering), CTCaer (jc_toolkit)
- Switch 2 on Linux: [bluez-switch2](https://github.com/novakpetya/bluez-switch2)
- Switch 2 protocol: [ndeadly/switch2_controller_research](https://github.com/ndeadly/switch2_controller_research), [joycon2cpp](https://github.com/TheFrano/joycon2cpp), SDL
- Axis conventions and calibration constants: [JoyShockLibrary](https://github.com/JibbSmart/JoyShockLibrary) by Jibb Smart
- Sensor fusion and gyro calibration: [GamepadMotionHelpers](https://github.com/JibbSmart/GamepadMotionHelpers) (MIT) by Jibb Smart
- [hidapi](https://github.com/libusb/hidapi), [SDL3](https://libsdl.org), [Dear ImGui](https://github.com/ocornut/imgui)
