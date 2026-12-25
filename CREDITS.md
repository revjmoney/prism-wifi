# Credits

Prism WiFi is a [JMSCNC](https://jmscnc.com) project by Rev. J. Money, released under the [MIT License](LICENSE).

The app code was written for this project. No third-party source files are included in this repository. These people and projects still deserve a nod.

## Shader techniques

- **Rainbow sheen on the orbs:** the cosine color palette popularized by [Inigo Quilez](https://iquilezles.org).
- **Compact hue to RGB math:** a form popularized by Sam Hocevar.
- **One-line noise used for dithering:** a snippet that has been passed around shader code for years, original author unknown. [The Book of Shaders](https://thebookofshaders.com/10/) explains it well.
- **Perfectly round orbs from flat squares:** sphere impostors, a long-standing real-time graphics technique.

## Ideas

- **Networks drawn as humps over their channels** is a view made familiar by apps such as [WiFiAnalyzer](https://github.com/VREMSoftwareDevelopment/WiFiAnalyzer) by VREM Software Development. No code from it is used here.

## Tools used to build it

- [Android NDK](https://developer.android.com/ndk) r27c, with Clang and LLVM. Small LLVM runtime pieces may be linked into the app (Apache License 2.0 with LLVM exceptions).
- `aapt` and [`apksig`](https://android.googlesource.com/platform/tools/apksig/) from the Android Open Source Project (Apache License 2.0).
- OpenJDK for signing, and FFmpeg for the animation in the README.

## Test hardware

- An Echo Show 5 set free by [LineageOS](https://lineageos.org) and the unofficial build by [R0rt1z2](https://github.com/R0rt1z2).

Android is a trademark of Google LLC. Echo is a trademark of Amazon.com, Inc. or its affiliates. This project is not affiliated with either.

Missing from this list? Open an issue and it will be fixed.
