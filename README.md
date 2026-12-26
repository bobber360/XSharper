<p align="center"><img src="logo.png" width="160" alt="XSharper logo"></p>

<h1 align="center">XSharper</h1>

<p align="center">
Anti-aliasing and sharpening for games on a real Xbox 360, set per game from the Xbox Guide.<br>
Plus a 30 FPS cap and a thread fix for Grand Theft Auto IV.
</p>

<p align="center"><b>v1.0.2</b> · Dashlaunch plugin for RGH / JTAG · dashboard 17559</p>

---

## What it does

XSharper is a Dashlaunch plugin. When a game hands over a finished frame, the plugin runs one extra shader over it
on the Xbox 360's own GPU, right before the picture goes to the TV. No game files are changed.

- **Anti-aliasing**: FXAA, or **XEdge**, our own filter that smooths jagged edges and leaves textures sharp.
- **Sharpening**: RCAS (the sharpener of AMD's FSR 1), or **XSharp**, our own, made for 720p games on a bigger TV.
- **In the Xbox Guide**: press the Guide button in a game, open **XSharper** (below *Open Tray*) and change the
  settings while the game is running. You see the result as soon as you close the Guide.
- **Per game**: every game remembers its own settings. New games start with everything off.
- **Grand Theft Auto IV extras**: [FPS CAP and CORES](#grand-theft-auto-iv-fps-cap-and-cores).

What it does **not** do: it doesn't raise the render resolution and it can't add detail that isn't in the picture.

<p align="center">
  <a href="images/guide_in_game.png"><img src="images/guide_in_game.png" width="49%" alt="XSharper in the Xbox Guide during a game"></a>
  <a href="images/guide_settings.png"><img src="images/guide_settings.png" width="49%" alt="XSharper's settings in the Xbox Guide"></a>
</p>
<p align="center"><sub>XSharper in the Xbox Guide during Import Tuner Challenge, and its settings.</sub></p>

## Screenshots

All captured on a real console at 720p and only zoomed in. Click an image for full size.

### Anti-aliasing

**Import Tuner Challenge** - look at the red needles

<p align="center"><a href="images/xsharper_aa_import_tuner.png"><img src="images/xsharper_aa_import_tuner.png" width="100%" alt="Import Tuner Challenge: Original, FXAA, XEdge"></a></p>

**Grand Theft Auto IV**

<p align="center"><a href="images/xsharper_aa_gta4.png"><img src="images/xsharper_aa_gta4.png" width="100%" alt="GTA IV: Original, FXAA, XEdge"></a></p>

### Sharpening

**Grand Theft Auto IV** - Original, RCAS 25%, XSharp 25%, and both together with XEdge

<p align="center"><a href="images/xsharper_sharpen_gta4.png"><img src="images/xsharper_sharpen_gta4.png" width="100%" alt="GTA IV: Original, RCAS 25%, XSharp 25%, RCAS + XEdge, XSharp + XEdge"></a></p>

## Requirements

- Xbox 360 with **RGH or JTAG** and **Dashlaunch**
- Dashboard **17559** (the menu entry is made for this version's Guide; tested only on it)
- Only if you build it yourself: Visual Studio 2010, the Xbox 360 SDK and xextool (see [Building the plugin](#building-the-plugin))

## Install

Get `XSharper.xex` from the [Releases](../../releases) page, or build it yourself (see
[Building the plugin](#building-the-plugin)). Then:

1. Copy `XSharper.xex` to the console, e.g. `Hdd:\XSharper.xex`.
2. Add it to a free plugin slot in `launch.ini`:
   ```ini
   [Plugins]
   plugin4 = Hdd:\XSharper.xex
   ```
3. Restart the console.
4. Start a game and press the Guide button: **XSharper** is in the tab with your profile's name, below *Open Tray*.
   In Aurora it is greyed out (*in game only*):

   <img src="images/guide_aurora.png" width="60%" alt="XSharper greyed out in Aurora">

> **Before you install any plugin:** know how to start your console without it. If it ever fails to boot, remove the
> line from `launch.ini` (e.g. with a `launch.ini` on a USB stick, or with the hard drive in a PC).

### Files on the console

| File | What |
|---|---|
| `Hdd:\XSharper.ini` | the settings of each game; delete it to start over |
| `Hdd:\XSharper.log` | a short log: start, settings per game, errors |
| `Hdd:\XSharper.png` | the icon of the menu entry (written again at every start) |
| `Hdd:\XSharper.boot` | the [boot guard](#boot-guard); deleted after a good start |

## Settings

Open **XSharper** in the Guide. **A** steps a value, **B** goes back.

| Row | Values | What it does |
|---|---|---|
| **AA** | OFF / FXAA / XEdge | anti-aliasing |
| **Sharpen** | OFF / 12% / 25% / 37% / 50% | strength of the sharpening |
| **Refine** | OFF / ON | less sharpening on grain and noise; with XSharp it also smooths them a little |
| **Type** | RCAS / XSharp | which sharpener |
| **FPS CAP** | OFF / 30 | *only in Grand Theft Auto IV* |
| **CORES** | OFF / ON | *only in Grand Theft Auto IV* |

### Which one should I use?

- **XEdge or FXAA?** Start with **XEdge**: cleaner edges and sharper textures. FXAA is a bit cheaper, and it touches
  some HUD numbers less.
- **RCAS or XSharp?** RCAS is subtle. XSharp is stronger and makes text and surfaces stand out more.
- **How much?** 12% or 25%. More looks harsh in most games.
- Games with large plain surfaces and hard edges (racing games, dashboards, HUD needles) gain the most. In games with
  very busy textures the difference is small.

### What it costs

Measured on a real console, 720p, standing still:

| Place | Off | FXAA | XEdge | XEdge + XSharp 25% + Refine |
|---|---|---|---|---|
| GTA IV, Roman's apartment | 39 FPS | 37 | 36 | - |
| GTA IV, street in Broker | 34 FPS | 32 | 31 | 29 |
| Rage | 59 FPS | 59 | 59 | - |

That is about 1.5 to 3 ms of GPU time per frame for anti-aliasing. A game that has time to spare loses nothing; a game
that is already limited by the GPU loses a few FPS.

## Grand Theft Auto IV: FPS CAP and CORES

When Grand Theft Auto IV is running, two more rows appear in the menu. They are hidden in every other game.

### FPS CAP

**GTA IV's frame rate is unlocked from the factory** on the Xbox 360. It jumps around between the low 20s and 40 or
more, and because the TV shows 60 pictures a second, those frames stay on screen for uneven times: one for 1 refresh,
the next for 3. That is why it feels jerky even when the FPS number looks good.

**FPS CAP: 30** holds every frame back until its turn, so each one stays on screen for exactly 2 refreshes.

- It is a frame limiter, like RivaTuner on a PC, not a V-Sync lock: if the game falls below 30, it is **not** pushed
  down to 20.
- The hand-over is tied to a fixed point of the TV's refresh, so it doesn't drift. On a quiet street 96-99% of the
  pictures were shown for exactly 2 refreshes.
- The console does less work. In Roman's apartment the CPU load went from 58% to 40% and the GPU load from 96% to 64%.
- It can't make a slow place faster. Where the game can't reach 30, you still see the drop.
- A finished frame may wait a few milliseconds, so input can feel very slightly later than uncapped.

### CORES

The Xbox 360's CPU has 3 cores with 2 hardware threads each: 6 threads, numbered 0 to 5. GTA IV runs its **main
thread** on thread 0 - and puts two of its own **helper threads** on the same one. In heavy traffic the main thread is
busy almost all the time, and the helpers have to wait behind it.

**CORES: ON** moves those two helper threads to **thread 5**, which has more room.

- At 720p that gave about **+1 to +1.5 FPS**, both in a traffic jam (better in 7 of 7 test rounds) and on a long drive.
  Thread 0 drops from about 95% to 75-80% busy, so a lower resolution can really pay off (see the results below).
- Nothing in the game's code is changed. If the plugin can't find exactly the two threads it expects, it leaves
  everything alone and shows **N/A**.
- **...** means that the threads are not moved yet. Close the Guide, wait a few seconds and look again: it shows **ON**
  once they are really moved.
- **OFF** puts them back at once.
- The threads appear while the game is loading, so after a start it takes a few seconds until a saved ON is applied.

### Even better together with XPatch360

[XPatch360](https://github.com/bobber360/XPatch360) applies game patches in memory. **Resolution 1120x630** takes load
off the GPU and **CORES** takes load off the main CPU thread. GTA IV needs both: with only one of them, the other side
holds the game back.

**Recommended settings:**

| | XPatch360 | XSharper |
|---|---|---|
| **Smoothest** | Resolution 1120x630 *(needs early patching)*<br>Traffic & Pedestrian Density 70%<br>Cheap Audio Effects<br>Disable Motion Blur | CORES: ON |
| **Nicer picture** | the same | CORES: ON, AA: XEdge |
| **Even 30 FPS** | the same | CORES: ON, AA: XEdge, FPS CAP: 30 |

**Results:** the same long drive around Roman's apartment every time, about 4 to 6 minutes, FPS averaged every
20 seconds. The first row of the 720p table is the game as it comes from the factory.

**1280x720**

| Patches | CORES | Effects | Average | 1% low | Slowest 20 seconds | GPU load |
|---|---|---|---|---|---|---|
| none | OFF | - | 30.1 FPS | 20.5 | 26.6 FPS | 95% |
| none | ON | - | 31.6 FPS | 21.8 | 27.9 FPS | 96% |
| density, audio, motion blur | ON | - | 31.7 FPS | 21.3 | 27.7 FPS | 96% |

**1120x630**

| Other patches | CORES | Effects | Average | 1% low | Slowest 20 seconds | GPU load |
|---|---|---|---|---|---|---|
| density, audio, motion blur, car detail | ON | - | **39.0 FPS** | **26.8** | **32.8 FPS** | 94% |
| density, audio, motion blur, car detail | ON | XEdge | 34.9 FPS | 24.5 | 29.1 FPS | 95% |
| density, audio, motion blur, car detail | ON | XEdge + XSharp 25% + Refine | 30.9 FPS | 21.0 | 28.2 FPS | 96% |
| none | ON | XEdge + FPS CAP 30 | 29.7 FPS *(30 is the limit)* | 21.7 | 28.8 FPS | **85%** |

- *1% low* is the average of the 1% lows of the 20-second parts. 20 means that some pictures stayed up for 50 ms.
- One drive per setting, and the traffic is different every time: don't read much into differences below 1 FPS.
- At 720p the GPU is the limit, so the patches alone change almost nothing there.
- XEdge together with XSharp and Refine is too much for this game if you want to stay above 30.

**Tip:** if you load the **original** `xbdm.xex` as a plugin (a developer tool), take it out for playing. On our console
it kept one of the six hardware threads about 90% busy in every game. Only the original does this: our own
[OpenXBDM](https://github.com/bobber360/OpenXBDM) used only about 10%, even with its PC monitor connected.

## Things to know

- The filters see only the **finished picture**, so the HUD and texts are processed too. XEdge and FXAA have a guard for
  thin text strokes, but it isn't perfect: thicker letters can change a little.
- Wires and lines thinner than a pixel stay broken up. The missing pieces are not in the picture, so nothing can smooth
  them.
- The effects pause while the Guide is open and come back about half a second after it closes.
- Best at 720p output, letting the TV scale the picture. Bigger outputs cost more and are not tested.
- Sometimes *Aurora Home* and the temperatures disappear from the Guide. Restarting the Aurora dashboard brings them
  back. We saw it now and then, and didn't find the cause.
- Tested with Grand Theft Auto IV, Import Tuner Challenge and Rage. Other games should work, but they are not tested.

### Boot guard

If the console goes down within about a minute of starting, twice in a row, the plugin installs nothing at the next
start and only writes its log. So a bug in XSharper should not be able to lock you into a boot loop. Two quick restarts
of your own count too: if XSharper is missing from the Guide once, just restart again.

### If something is wrong

Look at `Hdd:\XSharper.log`. A good start looks like this:

```
===== XSharper loaded
hud: Guide hook installed (string type 5)
gpu: memory E1B21000 (phys 01B22000), shaders OK
fps cap: ready, counter 49875000 Hz
hook installed
```

The last three lines appear when the first game starts.

## Building the plugin

You need:

- **Visual Studio 2010 Professional** (or higher) **with SP1**. Newer Visual Studio versions don't work with the
  Xbox 360 SDK; the Express edition isn't enough.
- **Xbox 360 SDK** (XDK) with the **Full Installation**. The XDK is Microsoft's and is not part of this repository.
- **xextool** 6.x (xorloser) to turn the devkit XEX into a retail one.

Then, in the `plugin` folder:

1. **Set your own xextool path.** Open `build.bat` in a text editor and change this line near the top:
   ```bat
   set "XEXTOOL=C:\Tools\xextool\xextool.exe"
   ```
   It must point to the program itself, not to its folder. Or simply copy `xextool.exe` next to `build.bat`.
2. Run **`shaders.bat`**. It compiles the 51 shaders. You need it once, and again only when a `.hlsl` file changes.
3. Run **`build.bat`**. The result is `plugin\bin\XSharper.xex`.

Both can be started with a double-click or from the *Xbox 360 Command Prompt*.

What matters for a Dashlaunch plugin:

| Setting | Why |
|---|---|
| `/DLL` + `xex.xml` with `<sysdll />` | a system DLL; without it the XEX is flagged as a title and Dashlaunch won't load it |
| `/ALIGN:128,4096` | 4 KB pages; images with 4 KB pages live at `0x9xxxxxxx`, where plugins go |
| `BASE=0x91E80000` | the loader never relocates plugins. If another plugin of yours uses this address, change it in `build.bat` |
| `xextool -m r -r a -e u` | retail format, unencrypted, no media/region limits |

Check the result with `xextool -l XSharper.xex`: *Retail*, *DLL Module*, no *Title Module*, *Load Address 91E80000*,
*Page Size 1000*.

## How it works

- **Hook**: an inline hook on the kernel's `VdSwap` (xboxkrnl #603), which every game calls to show a frame. It is
  installed when the first game starts, never in Aurora or the dashboard.
- **The pass**: our own GPU command list waits until the game's frame is done, reads the front buffer as a texture,
  draws it through the shader into EDRAM and copies the result back over the front buffer. Every GPU register it
  changes is saved before and restored after.
- **One pass for everything**: anti-aliasing and sharpening share one shader and most of their texture reads.
  Setting shader constants at this point hung the GPU, so every combination is its own compiled shader.
- **XEdge**: looks for a step in brightness, follows it both ways to find how long the stair is, works out where the
  real edge crosses the pixel, and mixes in the one neighbour across the edge by exactly that much. Pixels that are not
  on an edge leave the shader early. Against an 8x8 supersampled test picture it reached 39.6 dB (FXAA 38.1, untouched
  35.7; simulated on a PC).
- **XSharp**: fine detail plus a little local contrast, on brightness only. It holds back on strong edges, dark areas
  and flat surfaces, and limits the fine part so edges get no halos.
- **Menu**: the entry is added to the Guide's own scene (`hud.xex` 17559) with the console's own UI functions. On
  another version the plugin leaves the Guide alone.

### Code layout

- `plugin/XSharper.cpp`: the whole plugin
- `plugin/shaders/cas_ps.hlsl`: all filters; `shaders.bat` compiles the variants
- `plugin/build.bat`, `plugin/shaders.bat`, `plugin/xex.xml`: the build

## Credits

- **RCAS**: AMD FidelityFX Super Resolution 1, MIT License
- **FXAA**: Timothy Lottes, NVIDIA (rewritten after FXAA 3.11 Console)
- **XEdge** and **XSharp**: bobber360 & Claude
- **Xenia** for the documentation of the Xbox 360's kernel and GPU, **Aurora** (Phoenix), **Dashlaunch** for plugin
  loading, **xorloser** for xextool
- XSharper by **bobber360 & Claude**

## License

[MIT License](LICENSE). The licenses of the work it builds on are in [THIRD-PARTY.txt](THIRD-PARTY.txt).
