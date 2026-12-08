<div align="center">

# Left4Dead2-Autobhop

Lightweight external **Auto Bunny Hop** utility for **Left 4 Dead 2**.

Automatically performs bunny hopping while the **Space** key is held, providing smooth, consistent movement with minimal system resource usage.

![Platform](https://img.shields.io/badge/Platform-Windows-blue)
![Language](https://img.shields.io/badge/Language-C%2B%2B-00599C)
![IDE](https://img.shields.io/badge/Visual%20Studio-2026-purple)
![License](https://img.shields.io/github/license/Efah-Dev/Left4Dead2-Autobhop)

</div>

---

## ✨ Features

* Lightweight external application, a single `.exe`
* Modern C++ implementation
* No DLL injection
* Reads game memory using `ReadProcessMemory`
* Finds the game by process name (`left4dead2.exe`), so it works with both the **Direct3D 9** and the **Vulkan** renderer
* Automatically detects `client.dll`
* Automatically waits for the game to launch, and picks it up again after the game is restarted
* Automatically jumps only while the player is on the ground
* Hotkeys to turn autobhop on/off and to exit
* Minimal CPU and memory usage
* Easy to build and use

---

## ⚙️ How It Works

The application performs the following steps:

1. Waits for the `left4dead2.exe` process to start.
2. Opens the game process with read-only permissions.
3. Locates the base address of `client.dll`.
4. Reads the local player's `m_fFlags`.
5. Monitors the **Space** key while the game window is focused.
6. Presses jump when the player is on the ground and releases it in the air, so every landing starts a new jump.

Since the tool is completely external, no code is injected into the game process.

---

## 📥 Download

Only download the program from this repository's **[Releases](https://github.com/Efah-Dev/Left4Dead2-Autobhop/releases)** page, or build it yourself from source.

> [!WARNING]
> Never download or run "fixes", "diagnostic tools" or archives posted by other people in issues or comments.
> They are not from this project and are a common way to spread malware.

---

## 🚀 Build

Requirements:

* **Visual Studio 2026** (platform toolset `v145`) with the **Desktop development with C++** workload
* **Windows x64**

> Using Visual Studio 2022? Right-click the project → **Retarget Projects**, or set
> **Project Properties → General → Platform Toolset** to `v143`.

Open the solution:

```text
l4d2-autobhop.sln
```

Select the **Release x64** configuration and build the project.
The output is a single file: `bin\x64\Release\l4d2-autobhop.exe`.

---

## ▶️ Usage

1. Start **Left4Dead2-Autobhop** (before or after launching the game).
2. Launch **Left 4 Dead 2** from Steam.
3. Wait until the console says `Autobhop is now functional!`.
4. Hold the **Space** key in game.
5. Bunny hopping will be performed automatically.

> The console window stays open and shows the current status (for example `Autobhop: ON` / `Autobhop: OFF`).
> Its size is fixed. Closing the window also closes the program.

### Hotkeys

| Key          | Action                                                     |
| ------------ | ---------------------------------------------------------- |
| Hold `Space` | Autobhop                                                   |
| `F8`         | Turn autobhop on/off (only while the game is focused). A high beep means on, a low beep means off, and the console shows the new state. |
| `Ctrl` + `F9`| Exit the program (closing the console window works too)    |

Jump must be bound to **Space** in game (the default).

---

## 💡 Tips

* **Higher FPS gives better timing.** The program reacts to landing from outside the game, so the jump arrives at the earliest on the next frame. At low frame rates that delay is longer and some speed is lost. Raise or remove your `fps_max` limit if you can.
* HUD mods and crosshair overlays do not affect jump timing.
* Only one copy of the program can run at a time.

---

## ❓ Troubleshooting

| Problem | Solution |
| ------- | -------- |
| Stuck at `Waiting for Left 4 Dead 2...` | Make sure the game is actually running. |
| `Could not open the game process (access denied)` | The game runs as administrator. Run this program as administrator too. |
| Stuck at `Game loading...` | Wait until the game has finished loading. |
| Nothing happens when holding Space | Make sure the game window is focused, press `F8` to check that autobhop is on, and check that the game has not been updated (the offsets may need to be updated). |
| Jumps are sometimes mistimed | See **Tips** above (frame rate). |

When opening an issue, please use the bug report template and include your FPS, launch options and renderer.

---

## 🔧 Technical Details

This project utilizes:

* Win32 API
* ToolHelp32 Snapshots (process and module lookup)
* `ReadProcessMemory`
* Window Messaging (`SendMessageTimeout`)
* Modern C++ RAII wrappers for Windows handles

The application operates entirely from outside the game process without DLL injection or memory patching.

---

## ⚠️ Disclaimer

This project is provided for educational and research purposes only.

Using third-party software in online games may violate the game's Terms of Service and could result in warnings, restrictions, or permanent account penalties.
Left 4 Dead 2 is protected by **VAC**. Reading game memory from an external program does not make detection impossible. Use it at your own risk, preferably in local or private games.

The author assumes no responsibility for any misuse of this software.

---

## 📄 License

Licensed under the **MIT License**.

See the **LICENSE** file for more information.
