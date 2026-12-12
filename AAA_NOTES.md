# HighwayShaderVulkanAndroid — AAA lighting upgrade

Native Vulkan (C++17) engine, upgraded per the AAA spec. Build in
Android Studio (NDK + CMake 3.22.1); shaders compile to SPIR-V via glslc
with `-I shaders/` for `#include "pbr_common.glsl"`.

## Implemented
1. **Env probe fixed + unified PBR** — `updateEnvProbe()` now actually
   draws the atmospheric sky into all 6 cubemap faces (dedicated probe
   pipeline against the color-only render pass + probe UBO/DS, one
   submission per face), builds the mip chain, and is called from
   `renderFrame()` when dirty. One BRDF library (`shaders/pbr_common.glsl`:
   Cook-Torrance GGX, Smith Schlick-GGX, Fresnel-Schlick, clear-coat)
   shared by city/road; prop sun is elevation-scaled. No fixed sun
   radiance anywhere: sun color is computed on CPU from elevation
   (Beer-Lambert air mass, `lighting_system.h`) and passed via UBO.
2. **Atmospheric sky** — Rayleigh + Mie (Henyey-Greenstein) scattering,
   Beer-Lambert transmittance, dynamic sun disc/corona, sunset colours,
   layered FBM clouds with sun self-shadow march, horizon aerial haze.
3. **Cascaded shadow maps** — 4 cascades in a 2x2 atlas inside the
   existing 2048 depth image (1024/cascade), practical split scheme
   (lambda 0.72), texel-snapped centers, PCF 3x3 + adaptive slope bias,
   PCSS-lite widening on cascade 0. Cascade VP via push constants.
4. **Real IBL split-sum** — GGX-prefiltered probe sampled with
   `textureLod(roughness)`, irradiance from deepest mip, baked 256x256
   RG16F BRDF LUT (Karis) uploaded at startup.
5. **Clustered forward lighting** — 16x9x24 froxel grid, compute culling
   (`cluster_cull.comp`), GPULight SSBO (256 max, 32/cluster), physical
   inverse-square falloff with window, spot cone smoothstep. Street-lamp
   spots + city point lights, night-scaled intensity.
6. **GI (probe tier)** — sky probe irradiance (deepest mip) drives diffuse
   ambient everywhere; SSGI is the documented next tier.
7. **Volumetric fog** — analytic height fog (exponential density,
   Beer-Lambert integral along ray) with forward-scattering sun glow in
   city/road; clouds are layered density in the sky shader (quarter-res
   temporal volumetrics documented as remaining).
8. **Post** — histogram auto-exposure (256 log bins, quarter-res compute,
   2-frame-old readback, asymmetric time constants, target 0.18/Lavg),
   multi-scale bloom (half-res + 4-level mip pyramid, weighted in post),
   real DOF (CoC gather, focus 8.5 m; CA reduced to a light term),
   existing YCoCg TAA + GTAO + SSR + ACES kept.
9. **Performance** — quality tiers kept; half-res bloom, quarter-res
   histogram; LOAD_OP_DONT_CARE transient HDR; fixed light budget, no
   per-frame allocations in the light path; 16.67 ms budget target.
   Textures are procedural/baked (no ASTC assets to compress; if texture
   assets are added, ship ASTC with ETC2 fallback). Mipmaps everywhere.
10. **Procedural city** — facade grammar extended: storefront glass band,
    entrance canopy, window AC units on concrete shafts, roof parapet,
    on top of podium/cornice/balcony bands/stepped crown/HVAC/beacon.

## Verified (in VM, no NDK)
- All 23 shaders compile to SPIR-V with glslang (incl. new
  cluster_cull/histogram/pbr_common include).
- `vulkan_renderer.cpp`, `vulkan_context.cpp`, `procedural_city.cpp`,
  `world_manager.cpp`, `physics_engine.cpp`, `animation_system.cpp`,
  `mesh_gen.cpp`, `gltf_loader.cpp`, `lighting_system.h` pass
  `g++ -std=c++17 -fsyntax-only` (renderer/context against real Khronos
  Vulkan headers + minimal Android/SLES stubs).
- Fixed 3 pre-existing `VkBufferImageCopy{{...}}` double-brace inits that
  do not compile against real headers.

## Remaining / honest gaps
- Not built/run on device (no NDK in VM): first Android Studio build +
  phone run is the real test (validation layers recommended).
- TAA still camera-motion only (no object velocity buffer).
- SSGI, quarter-res temporal volumetric clouds, distributed SH probe
  volumes, dynamic shadows for local lights: next tiers.
- Probe captures sky only (not city geometry) — deliberate phone budget.

## Merge round (2026-12-12): best of A + B in one version
Version B = user-uploaded HighwayShaderVulkanAndroid_30_fbh8.zip, diffed file-by-file against A.

Taken from B (genuinely better):
- GPU BRDF LUT bake: `shaders/brdf_lut.frag` (Hammersley + GGX importance sampling, 64 samples, true Monte-Carlo split-sum integration) + `bakeBrdfLUT()` pipeline/framebuffer/descriptor layout, replacing A's CPU Karis approximation. LUT image is RGBA16F (matches rpHDRColor), sampled as `texture(uBRDFLut, vec2(NdotV, roughness)).rg`. CMake glob picks the shader up automatically.
- DOF autofocus: focus distance from screen-center depth (clamped 1.5–60 m) instead of A's fixed 8.5 m, in effect.frag.
- Subtle vignette in post.frag; exposure floor `max(uExposure, 0.25)` as a safety net under the histogram exposure.
- Cascade split distances 16.2/34.3/65.2/180 (practical-split values) instead of 16/34/65/180.
- `WorldManager::getVehicles()` accessor.

Kept from A (better than B's equivalent):
- Clustered forward lighting (froxel grid + cluster_cull.comp) over B's brute-force 128-light loop per fragment.
- Histogram auto-exposure (histogram.comp) over B's temporal exposure value.
- Unified `pbr_common.glsl` + CPU-computed sun colour (lighting_system.h) over B's per-shader GGX copies and in-shader sun.
- Multi-scale mip-pyramid bloom over B's single-texture bloom.
- Shadow cascade VP via push constant per cascade (A) vs B's UBO array + index push — equivalent, A already wired through all shadow pipelines.
- Facade grammar modules, volumetric height fog, descriptor pool sizing (160 SSBO).

Verification: all 23 shaders compile to SPIR-V with glslang (incl. brdf_lut.frag); vulkan_renderer.cpp passes g++ -std=c++17 -fsyntax-only against real Khronos Vulkan headers + Android/SLES stubs; world_manager.h syntax-clean. No NDK in VM — first Android Studio build + phone run is the real test.

## 60 FPS + HTML-grade materials round (2026-12-12, phone verdict: 30 FPS boxy/washed/sparkly)
Perf: Auto-60 dynamic resolution governor (internal HDR chain 0.55..tier-cap,
EMA frame time, post upscales, HUD shows %); sky dome drawn LAST with depth
test (FBM clouds only on uncovered pixels); effect pass skipped entirely when
GTAO/SSR/DOF off (descriptors read sceneColor directly); clustered lights
zero-count in daylight (empty fragment loop, fade in at dusk); 3 shadow
cascades on <=High (far quadrant cleared=lit), shadow cull 95 m, main cull
165 m, LOD detail 55 m, PCF 9->5 taps, POM 8 steps/14 m + self-shadow <9 m,
cloud fbm 4 octaves + 2-step shadow march, single-tap cloud/puddle noise.
Materials: road bake maps 2048 on High, stronger/wider alligator cracks,
rich dark asphalt (deep binder, bright aggregate, near-black crack seams),
specular AA (normal-variance roughness) + roughness floor + glint killed
(0.992 threshold, <4 m, x0.35) = white sparkle gone; sidewalk darker with
2 m slab joints/per-slab tone; concrete facades get real windows (3 m floors,
1.6 m bays, recessed dark glass, frame, slab lines, lit rooms at dusk,
axis-correct), glass curtain axis-correct + darker; richer facade palette
(brick/sand/slate), deeper car paint/vegetation, ambient cut for shadow
depth, post grade: black point + contrast S + vibrance + warm (his tuned look).
Verified: all 23 shaders SPIR-V via glslang 16.7; vulkan_renderer.cpp +
procedural_city.cpp g++ -std=c++17 -fsyntax-only vs Khronos Vulkan headers.
60 FPS itself is only proven on the phone.
