# OpenGL ES driver for Broadcom hawaii (VideoCore IV), Android 13 Tiramisu

This branch, `lineage-20.0`, is for **Android 13 (Tiramisu)** and is work in progress. The one
for Android 8.1 (Oreo) is `lineage-15.1`, the one for Android 7.1 (Nougat) is `cm-14.1`.

Path in the source tree: `hardware/broadcom/hawaii-gles`. Builds `libGLES_hawaii`, with OpenGL ES
1.1 and 2.0.

  - `vmcsx`: Broadcom's published driver source, with our changes (BSD licence, see the files)
  - `android`: what connects it to Android and to the kernel
  - `compat`: headers that Broadcom's source expects
  - `tests`: test programs, for example `gles_limittest`

Needs `gralloc` and `libuip` from `hardware/broadcom/hawaii`.
