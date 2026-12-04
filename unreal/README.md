# Joy-Con Input for Unreal Engine 5.8

Joy-Con, Joy-Con 2 and Pro Controllers in Unreal, with motion, pointer, mouse and rumble. Windows only.

## Add it to a project

1. Close Unreal. In your project's folder, make a folder called `Plugins` if there isn't one.
2. Copy the `JoyConInput` folder into it.
3. Open the project, go to **Edit > Plugins**, search for **Joy-Con Input**, tick it and restart Unreal.

Connect controllers the same way as in Joy Con HUB: pair Joy-Con 1 and Pro Controllers in Windows, and hold SYNC for Joy-Con 2. **Close Joy Con HUB and Steam first**, because only one program can use a controller at a time.

## Test your controllers

Search for **Joy Con Test Actor** in **Place Actors**, drag it into a level and press **Play**. Click the game window once.

- Each controller gets a box in its own color that turns with it, and a dot where it points.
- Aim at the middle of the screen and press **+** (right) or **-** (left) to recenter.
- Shake it to feel the rumble.

## Two ways to use it

**Input Actions:** in an Input Mapping Context, pick a key from the **Joy-Con** category. There's a set for (L) and one for (R). A Pro Controller uses (R).

| Key | What it gives you |
| --- | --- |
| Pointer 2D-Axis | Where it points. 0 = middle of the screen, X 1 = right edge |
| Gyro 2D-Axis | Turning speed in degrees per second, for aiming |
| Tilt 2D-Axis | Lean right / forward. 1 = a quarter turn. Never drifts |
| Mouse 2D-Axis | Joy-Con 2 used as a mouse: movement since the last frame |
| Shake | Pressed for a moment on every shake |

Normal buttons and sticks are Unreal's **Gamepad** keys, so existing gamepad controls just work. They match by position: Nintendo's **B** is **Face Button Bottom**, and **A** is **Face Button Right**.

**Blueprint nodes:** add the **Joy Con Subsystem** node and drag from it to find **Get Joy Con**, **Get Pointer Screen Position**, **Get Hit Under Pointer**, **Recenter**, **Play Rumble**, **Set Player Lights** and **Give To Player**.

## Recipes

- **Spin attack:** an Input Action (Digital) on **Joy-Con (R) Shake**. On *Triggered*: play your spin, then **Play Rumble**.
- **Collect things by pointing:** on *Event Tick*, **Get Hit Under Pointer** (Visibility channel). If it returns true, collect the hit actor and **Play Rumble** with Strength 0.2, Seconds 0.05, Frequency 320.
- **Pointer cursor:** on *Event Tick*, **Get Pointer Screen Position**, then **Set Position in Viewport** on your cursor widget.
- **Tilt to roll or steer:** an Input Action (Axis2D) on **Joy-Con (R) Tilt 2D-Axis**, used like a stick.
- **Motion aiming:** an Input Action (Axis2D) on **Joy-Con (R) Gyro 2D-Axis** with the **Scale By Delta Time** modifier, into **Add Controller Yaw / Pitch Input**.
- **A sword that follows your hand:** **Get Joy Con**, then set the sword's relative rotation from **Rotation**.

Give players a **Recenter** button. The pointer slowly drifts sideways, as it does on the Switch.

## Two players

Every controller starts with player 0. For a second player, call **Give To Player**, for example Hand *Left*, From 0, To 1.

## Releasing a game

Include the texts from `Source/ThirdParty/JoyConCore/licenses` in your game's credits.

## Building it yourself

```powershell
powershell -ExecutionPolicy Bypass -File unreal\build_plugin.ps1
```

This makes `dist\JoyConInput`. Run it again after changing anything in `core` or `unreal`.
