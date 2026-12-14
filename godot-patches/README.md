# Godot patches

Fixes of Godot the engine is built with before Godot releases them - each a pull request of
godotengine/godot, as its `gh pr diff`, named `<order>-<pull request>-<what it fixes>.patch`. The
`Makefile` applies them in the order the four digits of `<order>` give - a patch built on another
comes after it - to the `GODOT_VERSION`-stable clone and names the engine's build after them (`GODOT_BUILD`), so a patch added is a new release `godot-<build>-double`, built by
the `godot-engine` workflow - called first by the pull request's CI when the release is missing -
and fetched by `ci/fetch-godot.sh`. A game's `make release-linux`/`release-windows` builds the
template it misses itself.

A patch goes when the Godot version it is merged into is the one built.

A fix of our own that is no pull request is named `<order>-local-<what it fixes>.patch`.

* `0001-117669-auto-exposure-histogram.patch` - godotengine/godot#117669: auto exposure measures the
  picture by a histogram of its luminance (Rec. 709) in log2 steps between the min and max
  sensitivity and takes its log average (godotengine/godot-proposals#3080). Without it the
  picture's plain average of `max(r, g, b)` was measured: a cab's windows or the sky outside
  pulled it up, so no scale and sensitivities kept both a cab and the outside right - the outside
  burnt out with the cab's, a wagon's underframe stayed dark with the outside's
* `0002-118329-sdfgi-ambient-light.patch` - godotengine/godot#118329: SDFGI takes the environment's
  ambient light as the forward pass does (godotengine/godot#55104). Without it the ground within
  SDFGI's cascades, a cube around the camera, is darker than beyond them (MaSzyna-Reloaded/libreloaded#9)
  - with the reflections kept the sky's: the ambient light is diffuse only, as in the forward pass;
  the probes record where their rays reached the sky (the history's alpha) and the store pass
  gives the radiance the sky back there. Without it water within the cascades reflected the ambient
  colour - a grey, warm square on every river
* `0003-local-auto-exposure-metering.patch` - on `0001-117669-auto-exposure-histogram.patch`, auto
  exposure measures as Unreal Engine's histogram does: a pixel darker than the min sensitivity is
  counted at it, not left out (below a luminance of 0.005); the darkest pixels, in percent of the
  picture `RenderingServer.camera_attributes_set_auto_exposure_low_percent()` (10 by default; no
  property of `CameraAttributes`, so a plain Godot opens what sets it), and the brightest 10%
  (`HIGH_PERCENT`) are left out of the log average; the middle of the picture counts four times as
  much as its corners (center-weighted metering, `CENTER_WEIGHT`); and the exposure adapts in log2
  luminance, up and down alike. Without it an evening's dark ground went out of the measure, and
  its sky and lamps alone darkened the picture to black; a cab's window frame at the edges of the
  picture brightened it all
* `0004-local-resource-loader-gdscript-deadlock.patch` - a load waiting on a resource another thread
  loads (`ResourceLoader::_run_load_task()`, its sleeping wait) releases the mutexes the thread
  allows unlocking, as a wait within the WorkerThreadPool does. Without it a scene loaded with
  `load_threaded_request()` hung at random, forever: a script compiled in it held
  `GDScriptCache`'s mutex while it waited on the scene it preloads, and the worker loading that
  scene waited on the same mutex for the scene's own script (MaSzyna-Reloaded/libreloaded#11).
  The game's main scene hung behind its loading screen every few launches; a project of 256 such
  preloads hung 11 runs in 30 without it, none in 100 with it
* `0005-local-sdfgi-transparent-reflections.patch` - a transparent material within SDFGI's cascades
  takes the sky's reflection as smooth as it is (`min(1, roughness * 5)`, as `gi.glsl` does where
  an opaque surface's traced ray reaches the sky), and its reflection goes into the sky's at the
  last cascade, where `scene_forward_clustered.glsl` overwrote the blend. Without it water had a
  hard edge where SDFGI ends: blurred, darker probe reflections within, the sky beyond
* `0006-local-sdfgi-sharp-reflections.patch` - on `0005-local-sdfgi-transparent-reflections.patch`,
  a surface within SDFGI's cascades takes its reflection from the probes only as its lobe grows as
  wide as their texels (some 30 degrees, `SDFGI_OCT_SIZE` 6): from a roughness of 0.35, all of it
  from 0.6 (`SDFGI_PROBE_ROUGHNESS_FROM`, `SDFGI_PROBE_ROUGHNESS_FULL`), the opaque surfaces'
  (`gi.glsl`) as the transparent ones'. Below, the reflection is traced through the distance field
  and the sky's is taken where the ray leaves it. Without it a smooth surface of a roughness of 0.2
  and more - water raised by a wind - took a blur of everything around it from the probes, darker
  and duller than the sky's reflection beyond the cascades: a hard square on every lake. A traced
  ray takes as a hit only what it comes nearer to than it starts from the surface it leaves
  (`start_clearance`): the hit's softness grows to some 4 cells with the roughness, farther than
  the ray's start is pushed off its own surface, and water of a roughness of 0.15 and more traced
  its reflection into itself - dark within the cascades, the same square
* `0007-119867-tighter-directional-shadowmap-draw-rect.patch` - godotengine/godot#119867 (on
  godotengine/godot#119705, numerical stability of directional shadows far from the world origin):
  a directional light's shadow pass only draws the texel-snapped bounding rectangle of the camera
  frustum it actually covers within the stabilized, sphere-sized shadow map, instead of the whole
  square - this is GPU time, not resolution: the sampled texel density, `shadow_texel_size` and
  the cascades' world-space footprint are unchanged, so it does not sharpen shadows at any
  distance, only the overdraw cost of casters that fall in the (already wasted) square but outside
  the frustum's rectangle. The pull request's own `gh pr diff`, unchanged: 4.8 has the per-cascade
  `light_culler->prepare_directional_light_cascade()` it calls, which 4.7.2 lacked and the patch
  had to drop there
* `0008-local-directional-shadow-split-stability.patch` - on `0007-...`, for every split: drops
  its tighter draw rect (`USE_TIGHTER_DRAW_RECT`, `normalized_render_bounds` now always the full
  rect) and the far plane's snap to steps of `frustum_circumscribing_radius`
  (godotengine/godot#119705). Both are safe at the cascade distances Godot itself ships with, but
  a split given a short enough distance to sharpen a scene's own close-up content (the cab, here)
  exposed both as real, measured flicker - not from camera motion, a motionless camera flickered
  too (see `FINDINGS.md`, "a directional shadow split's sampled rect is Godot's own stabilized
  bounding sphere", 2026-11-26, for what was tried first and ruled out before this). The square
  the tighter draw rect would have saved GPU time on is small enough at a short split distance
  that the trade is not worth it; the far plane snap bought nothing a texel-grid-snapped x/y did
  not already give

  The flicker the player kept seeing after both turned out to not need a third mechanism at all -
  dropping the density patch entirely, for every split, already matches this entry's own first
  paragraph; an earlier draft of this note described a `cascade_prefers_density` flag kept for the
  far splits only, an intermediate design abandoned before it shipped (`FINDINGS.md`, "a directional
  shadow split's sampled rect is Godot's own stabilized bounding sphere, at any split distance")
* `0009-local-directional-shadow-snap-hysteresis.patch` - on `0008-...`: the stabilized sphere's own
  `Math::snapped()` re-centers the sampled square the instant the camera frustum's centroid crosses
  a single texel-grid line - at a short split distance that line is only centimetres away, close
  enough that ordinary camera or train motion crosses it often (2026-11-27 - frozen-camera,
  frozen-world captures of the cab and of the trainset's tail both came back bit-stable, confirming
  `0008` holds for a motionless camera; the same cab, genuinely moving, popped a single frame at a
  time on a dashboard gauge's own reflection with the camera's own motion proven smooth throughout -
  a steady, continuous path, no jitter of any kind in its own transform). Every re-center moves the
  whole square, so the shadow it draws visibly jumps a frame each time it does - confirmed by
  widening the cab's own first split back toward its old 20 m as a diagnostic (not a fix: the
  operator wants every close shadow sharp) and watching the same capture's jumps disappear. The
  patch keeps a cascade's last center from the frame that set it until the camera has drifted
  `HYSTERESIS_UNITS` (8) grid lines past it, not merely back across the nearest one - ordinary noise
  or slow drift near a single line no longer re-centers every frame it touches, only sustained
  travel past several does - and grows the sampled square by the same margin so it still contains
  the frustum while its center is stale: a fixed, tiny fraction of the square's own size at any
  split distance, so it costs none of the sharpness a tight split earns. Adds the per-cascade
  center and a valid flag to `InstanceLightData`, the first state `_light_instance_setup_directional_shadow`
  keeps from one frame to the next - every split before it was computed fresh, with nothing of the
  previous frame's cascade kept or read.

  Built and run (2026-11-27); the operator reported the exterior view's free-look camera
  (`FollowView`, orbiting at a held right mouse button) still popped just as often with the first
  version of this patch, standing still was fine. It turns the frustum's centroid by rotation alone -
  a fast orbit crosses many grid lines in a single frame, more than any margin small enough to keep
  sharpness can absorb in one step. When the drift is more than one margin's worth, the center is
  now moved only
  one margin closer to where it belongs and re-snapped onto the grid, instead of jumping straight
  there - the same size step an ordinary recenter already took, repeated every frame the orbit
  continues, reading as the shadow sliding to catch up rather than one frame teleporting it; if even
  that one step would still leave the real frustum outside the margin (motion too large for stepping
  to keep up with), the center jumps the rest of the way at once instead, the same single pop as
  before stepping existed - a clean pop beats the shadow sampling outside the square it was drawn
  on. Confirmed fixed for the exterior/free-look case (2026-11-27, operator's own play test); the
  cab's own residual flicker while driving, faster the faster the train went, was not - a fixed
  margin only buys time against sustained travel in one direction, never immunity from it, however
  high it is raised
* `0010-local-directional-shadow-cascade-anchor.patch` - on `0009-...`: a new, generic RenderingServer
  call, `instance_light_set_shadow_cascade_anchor(light_instance, origin, enabled)`, lets every
  cascade of a directional light's shadow read, snap and step its grid position relative to a
  world-space point the caller supplies instead of always the raw camera frustum centroid. A point
  that travels together with the anchor (the frustum centroid included - true of a camera rigidly
  mounted to whatever it is anchored to, a cab to its own vehicle) then reads as standing still here
  however far or fast the anchor has actually moved through the world, removing `0009`'s margin's
  travel term outright instead of only buying time against it: `0009`'s hysteresis and stepped
  catch-up still apply on top, now against whatever drift is left between the camera and its anchor
  (a curve, a pitch) rather than against travel itself. Disabled (the plain camera frustum centroid,
  exactly as before) unless a caller turns it on - a plain Godot has no such method at all, called
  by name (`RenderingServer.has_method(...)`) the same way every other patch-only call in this
  addon is. No concept of a vehicle, or of a game, anywhere in this patch: it takes a bare point and
  nothing else, same as every other call on this RID. Which point to anchor to, and when, is a
  policy decision for whatever owns the light - `addons/libreloaded/environment/sky_environment.gd`'s
  `set_shadow_cascade_anchor()` is the one place in the addon that forwards a point to it; a sky
  backend that actually knows what a vehicle is decides what to send it and when. Not yet built and
  run (2026-11-27) - `sudo nixos-rebuild switch` and an actual drive at speed is the real word on
  whether the cab's residual flicker is gone
* `0011-local-directional-shadow-penumbra.patch` - a directional light's soft shadow (a
  `light_angular_distance` above 0 and a `shadow_blur` above 0) is as dark as the light's hard one
  where it is in full shadow, and only that one shadow is drawn:
  * its penumbra is as wide as the light's angular size spans over the distance between the
    blocker and the receiver, times the blur (`sample_directional_soft_shadow()`): the search
    radius it is scaled from spans the angle over the receiver's distance from the split's near
    plane, so the penumbra is that radius times the blocker-to-receiver distance over the
    receiver's own distance (`1.0 - pssm_coord.z` in the reversed depth). Godot divided by the
    blocker's distance from the near plane instead, as a point light's PCSS does where the light
    stands at the near plane: a caster near the top of a split's range - a mast, a catenary, a
    roof - came out with a penumbra as wide as the whole split. Omni and spot lights keep Godot's
    formula, right for a light that is a point
  * with `directional_shadow_blend_splits` it blends into the next split over the last tenth of
    its own only, as the hard shadow (the PCF path) does. Godot blended it over the whole split
    (`smoothstep(0.0, split.x, depth)`), so halfway into a split half of the shadow was the next,
    coarser split's: two shadows lay over each other, and where they did not meet each was half as
    dark

  Without it any blur above 0 left the sun's shadows pale and doubled while 0 kept them sharp and
  dark (the scenery's and the cab's blur had to go to 0, 2026-12-11)
* `0012-local-directional-shadow-atlas-debug-double-precision.patch` - the directional shadow
  atlas's debug draw (`Viewport.DEBUG_DRAW_DIRECTIONAL_SHADOW_ATLAS`) takes the camera frustum's
  corners from `Projection::get_endpoints()` into a `Vector3` array and converts them to the
  floats of its vertex buffer. Without it `DebugEffects::draw_shadow_frustum()` had them written
  straight into a buffer of 8 x 3 floats, 96 bytes, which a double precision build's `Vector3`s
  overran by as much again every frame of the mode - the heap broken under whatever touched it
  next: `double free or corruption` in a dictionary handed to a script, a segfault in the road
  vehicles' step, `corrupted double-linked list` (MaSzyna-Reloaded/libreloaded#154). Built and run
  in the game with the atlas drawn (2026-12-11)
* `0013-local-directional-shadow-depth-clamp.patch` - a directional light's shadow pass (the one
  that pancakes) is drawn with the rasterizer's depth clamp (`enable_depth_clamp`, a `depth_clamp`
  bit of the Forward+ pipeline key, precompiled for the 16 and 32 bit shadow formats) instead of
  the vertex shader moving every vertex in front of the light's near plane onto it. Godot's
  per-vertex clamp moved one end of a long triangle and not the rest, so the depth interpolated
  across it came out metres too far from the light: a scenery triangle hundreds of metres long - a
  fence along the track - running towards the sun crossed the first split's near plane (2 x the
  split's radius + the pancake size above it, some 40 m) and sank under the ground it should
  shade, which stayed lit in front of the camera while the next split, its near plane hundreds of
  metres up, drew the shadow. Clamped per fragment, every fragment keeps its own depth and only
  the ones in front of the near plane end on it. Omni and spot lights and the camera's depth
  prepass keep clipping at the near plane; the mobile renderer and GLES3 are untouched. Needs the
  device's `depthClamp` feature, which Godot enables where the device has it (every desktop
  Vulkan driver does). Built and run in the game: the fence's shadow on Wrzosy reaches the camera
  (2026-12-12)
* `0014-local-runtime-texture-streaming.patch` - a new class, `RuntimeStreamedTexture2D`, in
  4.8's `texture_streaming` module: a texture made at run time that `TextureStreaming` streams as it
  streams an imported `StreamedTexture2D`, by the same per-material feedback, budget and
  `max_ops_per_second`. Its creator calls `setup(width, height, format, mipmap_count, mip_loader)`
  once; `mip_loader` takes a level and returns the mipmap chain from it down, and is called on the
  streaming's I/O thread for every level the feedback asks for. A `first_image` the creator read
  ahead - any level - is drawn first, so a creator that reads its files on a worker reads none on
  the thread making the texture. Without it only a texture imported
  with the streamed importer was streamed, and a texture read from a file outside the project at
  run time - every texture of a game's own data loaded as an `ImageTexture` - stayed resident at
  full size whatever the budget. Without streaming enabled, or with the Compatibility renderer,
  the texture loads the best level allowed once. No file format is known to the class; a plain
  Godot has no such class at all, and a caller checks `ClassDB.class_exists()` first
* `0015-115027-native-motion-blur.patch` - godotengine/godot#115027 at
  `8183952e89a7093477cf0e3447497cc4a0fd635b`, hand-adapted to 4.8-stable after patches
  `0001` through `0014`: Forward+'s native, depth-aware motion blur. It separates object motion,
  camera translation and camera rotation, applies a soft activation threshold, dilates dominant
  velocities by tile and reconstructs the blur with depth tests instead of smearing the whole
  colour buffer. It also keeps previous mesh and particle transforms for their motion vectors.
  `SkyEnvironment` enables it with a half-frame shutter, half of the object motion, 0.3 of the
  camera's movement and none of its rotation, so wheels, vehicles crossing the view and the ground
  passing by blur while turning the camera stays sharp. The player can turn the feature off and
  adjust these four levels
* `0016-local-motion-blur-double-precision.patch` - on `0015-...`: a fix to the original pull
  request godotengine/godot#115027 itself, not to its adaptation here; it applies to the pull
  request's own head as it is, and goes once the pull request has it. The pull request's preprocess
  shader does not know double precision builds. It read the previous frame's camera 16 bytes off and took
  the negated camera origin as it is, so the camera's own motion came out as object motion and the
  ground near the camera blurred at speed. The shader is now compiled with `USE_DOUBLE_PRECISION`
  and takes the camera's movement between the frames from both parts of the split origins
* `0017-local-motion-blur-relative-motion.patch` - on `0016-...`: another fix to the original pull
  request godotengine/godot#115027 itself. It scaled an object's own motion and the camera's movement
  separately and added them back, so where the two cancel out - a moving vehicle's interior around
  the camera riding in it - turning the camera blurred the interior at the object strength with both
  camera multipliers at zero, and where they add up - an oncoming vehicle seen from a moving one -
  lower camera multipliers took the blur off the passing vehicle. Now a surface that moves in the
  world is blurred by its whole motion relative to the camera at the object multiplier, a static one
  at the camera movement multiplier, and the camera's rotation only ever at its own
