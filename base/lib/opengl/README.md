# `base/lib/opengl/` - Silicon Graphics OpenGL 1.1 + GLU + GLUT

> Classic 1992–1997 Silicon Graphics Red Book immediate-mode OpenGL 1.1, GLU,
> and GLUT - with **zero SDK headers, zero `libGL`, zero Mesa, zero `-lvulkan`,
> zero `glslc`, and zero `-lm`**: automatically hardware-accelerated via
> zero-header Vulkan 1.0 (Intel Arc, AMD, NVIDIA, MoltenVK, Lavapipe) with
> instant C99 software fallback!

## Why OpenGL 1.1?

OpenGL eventually went all the way to 4.6, but **OpenGL 1.1 (1997)** is the
historical and pedagogical sweet spot:

- It added texture objects (`glBindTexture`) and vertex arrays on top of SGI's
  original 1992 OpenGL 1.0 immediate mode (`glBegin`/`glEnd`, `glMatrixMode`,
  `glPushMatrix`/`glPopMatrix`, `gluPerspective`, `glOrtho`, `gluLookAt`,
  `glutSolidTeapot`).
- Microsoft froze `opengl32.dll` on Windows at OpenGL 1.1 forever, so 1.1 became
  the universal baseline of the Silicon Graphics Red Book and every CS graphics
  course of the era - before GLSL shaders arrived in 2.0 and before fixed-function
  immediate mode was deprecated and stripped in 3.0+.
- Because `glOrtho` + alpha-cutout textured quads are part of the exact same
  pipeline, OpenGL 1.1 also works as a **rotated, scaled, tinted 2D
  sprite engine** as well as a classic 3D workstation renderer.

## What's Inside

| File | What it is |
| :--- | :--- |
| [`gl_vk.h`](gl_vk.h) | Zero-header, zero-`-lvulkan`, zero-WSI **Vulkan 1.0** offscreen GPU backend with embedded pure SPIR-V 1.0 shaders (543 words total). Dynamically loads `libvulkan.so.1` / `vulkan-1.dll` / `libvulkan.1.dylib` at runtime, prefers hardware GPUs (e.g. Intel Arc with `HOST_CACHED` unified-memory readback), renders crisp true-color 24-bit RGB without Wayland/X11/Win32 swapchain issues, and falls back to CPU software when absent. |
| [`gl_sw.c`](gl_sw.c) | Strict ISO C99 OpenGL 1.1 + GLU + GLUT pipeline (zero `-lm`, zero external libs). Combines 4×4 matrix stacks, Blinn-Phong lighting, and built-in GLUT solids (`CUBE`, `SPHERE`, `TORUS`, and the Martin Newell **Utah Teapot**) with BOTH hardware Vulkan 1.0 (`gl_vk.h`) and a full C99 software rasterizer, live-switchable mid-frame. |
| [`gl.shimu`](gl.shimu) | `shimu` OpenGL 1.1 (`gl/*`), GLU (`glu/*`), and GLUT (`glut/*`) library. Compiles & caches `gl_sw.c` + `gl_vk.h` once into your temp directory (`cc`/`gcc`/`clang`/`cl`), batches each frame into a single IPC write, blits true-color RGB24 via `gfx/blit-rgb`, wraps the viewport in a crisp 1:1 native IRIX 4Dwm workstation titlebar (`"sans"` font with exact `gfx/text-size` clipping), and runs across Wayland, X11, Cocoa, Win32, Web, SSH TTY, and Headless. |
| [`examples/gl_showcase.shimu`](examples/gl_showcase.shimu) | Interactive 3-scene SGI Red Book showcase: **Scene 1** gleaming lit Utah Teapot + orbiting Torus & Sphere over perspective-correct checkered floor with fog; **Scene 2** textured Cube + Geometry Lab; **Scene 3** `glOrtho` 2D rotated/scaled/tinted alpha-cutout sprite playground. |
| [`test_gl.shimu`](test_gl.shimu) | Automated headless verification suite (clear color, 32-bit Z-buffer occlusion, Blinn-Phong lighting gradient, perspective texture mapping, `glOrtho` 2D alpha-cutout sprites, solid vs wireframe Utah Teapot, and all 3 showcase scenes). |

## Quickstart

```sh
# Launch the 640x480 true-color interactive showcase (auto-uses Intel Arc / AMD / NVIDIA Vulkan GPU!)
./shimu base/lib/opengl/examples/gl_showcase.shimu

# Force CPU software mode, choose a specific GPU, or render at 960x720
./shimu base/lib/opengl/examples/gl_showcase.shimu --gpu sw
./shimu base/lib/opengl/examples/gl_showcase.shimu --gpu Intel --width 960 --height 720
./shimu base/lib/opengl/examples/gl_showcase.shimu --wireframe
./shimu base/lib/opengl/examples/gl_showcase.shimu --scene 1
./shimu base/lib/opengl/examples/gl_showcase.shimu --scene 2

# Render over SSH in any 24-bit terminal
./shimu base/lib/opengl/examples/gl_showcase.shimu --backend tty

# Run the automated verification suite
./shimu base/lib/opengl/test_gl.shimu
```

**Interactive controls (`gl_showcase.shimu`):**
- **Mouse drag**: orbit camera (Scenes 1–2) or steer starfighter (Scene 3)
- **`1` / `2` / `3` / `Space`**: switch scene
- **`G`**: toggle live **Hardware Vulkan GPU ↔ C99 Software CPU** mid-frame
- **`W` / `L` / `F` / `P`**: toggle Wireframe / Blinn-Phong Lighting / Fog / Pause
- **`Esc` / `Q` / `[X]`**: quit

---

> **Clean-room & trademark notice:** This is an independent clean-room implementation of the OpenGL 1.1 / GLU / GLUT fixed-function API written from scratch with zero original SGI, Mesa, or Khronos source code or SDK headers. *Silicon Graphics (SGI)*, *IRIX*, *OpenGL*, and *Vulkan* are trademarks of their respective owners (Hewlett Packard Enterprise / Khronos Group). Not affiliated with or endorsed by any of them.
