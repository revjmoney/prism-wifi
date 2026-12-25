<div align="center">

# ▓▒░ PRISM WIFI ░▒▓

### Your airwaves, in chrome.

**Every Wi-Fi network around you, as a glossy orb you can spin.**<br>
One C file. Raw OpenGL. About 100 KB. No ads, no accounts, no internet permission.

<img src="docs/prism.gif" alt="Orbs circling, then flying into a glowing channel spectrum" width="600">

[**Download the app**](https://github.com/revjmoney/prism-wifi/releases/latest) &nbsp;·&nbsp; [**jmscnc.com**](https://jmscnc.com) &nbsp;·&nbsp; [Credits](CREDITS.md) &nbsp;·&nbsp; [MIT License](LICENSE)

</div>

---

## Two ways to look at it

| Orbit | Spectrum |
|---|---|
| ![Orbit view](docs/orbit.png) | ![Spectrum view](docs/spectrum.png) |
| You are the chrome ball in the middle. **Closer and bigger means a stronger signal.** The network you are on gets a ring and a beam. | The same orbs land on glowing peaks laid out by channel. **Tall and crowded means pick another channel.** |

**Color is the band:** pink to yellow is 2.4 GHz, mint to violet is 5 GHz, lime is 6 GHz.

A ring sweeps across the floor each time a scan lands. Your own signal updates every second. Everything else updates about every 31 seconds, because Android limits how often apps may scan.

## Controls

| Do this | Get this |
|---|---|
| **Tap** | Flip between Orbit and Spectrum |
| **Drag** | Spin the scene |
| **Hold for a second, let go** | Demo mode, with made-up networks for safe screenshots |

Everything pictured here is demo mode. Disco Toaster is not a real router. Probably.

## Install

<img src="docs/phone.png" alt="Prism held upright" width="200" align="right">

1. Get the APK from the [latest release](https://github.com/revjmoney/prism-wifi/releases/latest).
2. Open it and allow the install when Android asks.
3. Allow **precise location** and keep location switched on. Android requires it for Wi-Fi scanning.

**Runs on** Android 8 and newer, on 32-bit ARM, 64-bit ARM and 64-bit Intel devices.

**Tested on** an Echo Show 5 (2nd gen) running LineageOS 18.1, at about 40 to 60 fps on its tiny chip. The 64-bit builds have not been tried on real hardware yet, so if you run one, open an issue and say how it went.

**Your privacy:** Prism asks for no internet permission, so it has no way to send your network list or location anywhere.

<br clear="right">

## Under the hood

- **One file:** the whole app is [`prism.c`](prism.c). No Java code, no engine, no libraries to bundle.
- **Fake spheres, real shine:** each orb is a flat square. The shader works out the sphere, the studio lights, the rainbow edge and the reflection for every pixel.
- **Mirror floor:** the scene is drawn twice, once upside down.
- **JNI only where Android insists:** scanning, permissions and drawing text.

## Build it yourself

`build.sh` runs on Linux. Point these at your own copies if they live somewhere else:

| Variable | What it is |
|---|---|
| `NDK` | The `toolchains/llvm/prebuilt/linux-x86_64` folder of the Android NDK (r27c used here) |
| `TOOLS` | A folder with `aapt`, `apksigner.jar`, `apksig.jar` and `android.jar` |
| `JDK` | A Java JDK, only used for signing |

Make a signing key once, then build:

```sh
printf 'your-password' > signing.pass
keytool -genkeypair -keystore signing.jks -storepass "$(cat signing.pass)" \
  -alias prism -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Prism"
./build.sh && adb install -r prism.apk
```

---

<div align="center">

**JMS // CNC**

Independent CNC software, audio tools, games and hobby utilities by Rev. J. Money.<br>
*Trust me. I watched the simulation.*

### Got a CNC with a rotary axis? Meet [RotatoCAM](https://rotatocam.com).

4-axis rotary CAM and G-code generator for Windows and Linux, with a free Community Edition preview.

**Like Prism? Keep the lab lights on:**<br>
[Buy Me a Coffee](https://buymeacoffee.com/revjmoney) &nbsp;·&nbsp; [Patreon](https://patreon.com/jmscnc)

[**jmscnc.com**](https://jmscnc.com) &nbsp;·&nbsp; [**rotatocam.com**](https://rotatocam.com)

</div>
