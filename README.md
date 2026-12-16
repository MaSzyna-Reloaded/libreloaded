# libreloaded

The core of Rails Reloaded. It is a C++ GDExtension for the Godot Engine with a GDScript addon. It
contains what every railway simulation needs: servers for vehicles, cabins, the player and
cameras; tracks, traction and signalling; sceneries, scenarios and Lua scripts; and a test harness.

Everything specific to one simulation is a **plugin**: its vehicles and their physics, its file
formats, sceneries, cabins and rendering. A plugin is a separate repository, compiled into the same
library. A game is built from the core and the plugins it needs. An example of a plugin is
[libmaszyna](https://github.com/MaSzyna-Reloaded/libmaszyna).

## Layout

| Path | Contents |
|------|----------|
| `src/` | C++ sources of the core |
| `addons/libreloaded/` | the Godot addon: GDScript, scenes, shaders, editor plugins |
| `doc_classes/` | API reference of the C++ classes, also shown in the editor's help (F1) |
| `demo/` | the test project, with the tests in `demo/tests/` |
| `docs/` | pages of the documentation site |
| `vendor/` | gut, gnd-sfx and Lua, as submodules |
| `godot-cpp` | Godot's C++ bindings, as a submodule |
| `ci/` | the Linux SDK Docker image and `fetch-godot.sh` |

## Requirements

- Godot 4.8, **double precision**. The binary is expected as `godot-double`; set `GODOT=<binary>`
  to use another name. A single precision Godot cannot load the library.
- CMake 3.30 or newer, Python 3 and a C++17 compiler.

## Getting started

```bash
git clone --recursive https://github.com/MaSzyna-Reloaded/libreloaded
cd libreloaded
make compile-debug        # or just: make
make run-tests            # runs the GUT tests of demo/ headless
```

`make compile-release` builds the release library. The library is written to
`demo/bin/libreloaded/`. To enable the `DEBUG` macro, add `LIBRELOADED_DEBUG=ON`. The build uses
all CPU cores but two.

The build uses `ccache` if it is installed, and works the same without it, only slower. All
checkouts under your home directory share its cache.

### Other platforms

| Target | Builds |
|--------|--------|
| `make compile-release-linux` | the Linux release library in the Linux SDK container, with an old glibc so it runs on older distributions |
| `make compile-windows-debug`, `compile-windows-release` | Windows, cross-compiled with MinGW |
| `make cross-compile-debug`, `cross-compile-release` | Linux and Windows together |
| `make compile-android-debug`, `compile-android-release` | Android, using the NDK in `ANDROID_NDK_ROOT` |
| `make compile-profiling` | `template_debug` with `RelWithDebInfo`, for profiling |

For Android, see also
[Godot's documentation](https://docs.godotengine.org/en/stable/tutorials/export/exporting_for_android.html).

## Plugins

A plugin is a directory with a `plugin.cmake` file. Pass it to the build in `LIBRELOADED_PLUGINS`.
Separate several plugins with `;`. Paths are relative to this repository or absolute.

```bash
make compile-debug LIBRELOADED_PLUGINS=<plugin directory> GODOT_PROJECT_DIR=<Godot project>
```

The `plugin.cmake` file adds the plugin's sources and `doc_classes` to the library, links its addon
into the project and names its main class, a `ReloadedPlugin`. Usually you build a plugin from its
own repository: its `Makefile` calls this repository's targets with itself as
`LIBRELOADED_PLUGINS`. The extension points are described in the documentation, under
"Architecture".

## Simulation timing

The simulation is stepped before anything reads it. `SimulationServer` advances its clock on
`SceneTree`'s `process_frame` signal, which is emitted before any node's `_process`. Then
`VehicleServer::stepping_advance()` steps every registered vehicle implementation. So rendering,
the cabin, the HUD and the cameras always see the vehicles' positions for the current frame. How an
implementation steps its vehicles internally is up to the implementation.

## Documentation

The documentation is a Jekyll site. It contains the pages in `docs/` and an API reference generated
from `doc_classes/` and from the `##` comments in the scripts. When the library is built with
plugins, the API reference also contains their classes, and `DOCS_SOURCE=<plugin>` builds the
plugin's own site from its `docs/`.

```bash
make docs-site [LIBRELOADED_PLUGINS=... DOCS_SOURCE=...]  # builds the site in build-docs/site
make docs-server                                          # serves it locally (Jekyll, or Ruby in Docker)
make docs-pdf                                             # builds one PDF, build-docs/reloaded-docs.pdf
make docs                                                 # updates doc_classes/ from the built library
```

`make docs` updates the XML of every class in the library and puts each file into the repository
that declares the class. The editor's help (F1) shows the same reference, for the core and for
every plugin built into the library.

## Code quality

```bash
make style-check [STYLE_FILE=<file>]   # clang-format and clang-tidy
make style-fix [STYLE_FILE=<file>]     # clang-format only; fix clang-tidy findings by hand
make install-git-hooks                 # once per clone: a pre-commit hook that checks .uid files
```

Both style targets use this repository's `.clang-format` and `.clang-tidy`. They skip `src/gen` and
vendored code in plugins. With `LIBRELOADED_PLUGINS` set, they also check the plugins' sources. The
coding rules are in `AGENTS.md` and `CODE_STYLE.md`.

## CI

- `build`: tests and the library for each platform, on pull requests.
- `style-check`: clang-format and clang-tidy, on pull requests.
- `docs`: builds the site, and publishes it on GitHub Pages from `main`.

## Engine

Godot publishes no double precision build, and the one the library is built for carries fixes
Godot has not released yet. It is built by
[godot-reloaded](https://github.com/MaSzyna-Reloaded/godot-reloaded) alone - its engine modules and
patches, its toolchains, its release workflow - and published there as the release
`<version>-<commit>`. libreloaded only names the release it uses (`GODOT_BUILD` in the `Makefile`)
and fetches its editor and export templates (`ci/fetch-godot.sh`, `make $(make -s
godot-bin)/<file>`) - in this repository's CI and in the CI of plugins and games. A new engine is a
commit of godot-reloaded, its release published, and `GODOT_BUILD` moved to it.

What libreloaded calls of it, always by name, so that a plain Godot's editor still compiles and
runs the scripts:

* `RenderingServer.camera_attributes_set_auto_exposure_low_percent()` (godot-reloaded's
  `patches/0003-local-auto-exposure-metering.patch`) - `SkyEnvironment`'s
  `auto_exposure_low_percent`: raised, a cab's window frame or a dark wagon near the camera does
  not brighten the picture
* `RenderingServer.instance_light_set_shadow_cascade_anchor()` (`patches/0010-local-directional-
  shadow-cascade-anchor.patch`) - `SkyEnvironment.set_shadow_cascade_anchor()`, the one place that
  forwards a point to it; a sky backend that knows what a vehicle is decides what to send and when
* `CameraAttributes`' motion blur properties (`patches/0015-115027-native-motion-blur.patch`) -
  `SkyEnvironment` turns it on with a half-frame shutter, half of the object motion, 0.3 of the
  camera's movement and none of its rotation, so wheels, vehicles crossing the view and the ground
  passing by blur while turning the camera stays sharp; the player can turn it off and adjust the
  four levels
* `RuntimeStreamedTexture2D` (godot-reloaded's module `reloaded_texture_streaming`) - a texture
  read at run time streamed as an imported one; a caller checks `ClassDB.class_exists()` first

The Linux release library is built in the Docker image `ghcr.io/maszyna-reloaded/linux-sdk`. The
image is tagged with a hash of `ci/docker/linux-sdk/Dockerfile`. When the Dockerfile changes, CI
builds and publishes the new image once (`make linux-sdk-image-push`). Nobody has to publish it by
hand.

If you found a bug, have a suggestion or want to join us, open an
[issue](https://github.com/MaSzyna-Reloaded/libreloaded/issues) or start a
[discussion](https://github.com/MaSzyna-Reloaded/libreloaded/discussions).
