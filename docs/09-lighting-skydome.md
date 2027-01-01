# Lesson 09 — Deferred Lighting, Hemisphere Ambient/IBL, & Procedural SkyDome

- **Branch**: `tutorial-09-lighting-skydome`
- **Previous**: [Lesson 08 — Deferred G-Buffer & Materials](08-deferred-gbuffer.md)
- **Next**: [Lesson 10 — Exponential Shadow Maps (ESM)](10-esm-shadows.md)
- **Prerequisites**: Lesson 08, Phong/Blinn-Phong shading, gamma/sRGB vs. linear color spaces, alpha/additive blending.

## Learning Objectives
1. Accumulate ambient, directional, and multiple local point lights into a **linear HDR framebuffer (`RGBA16F`)**.
2. Correctly decode **sRGB inputs to linear space** before lighting and apply **single Reinhard tone mapping + gamma encoding** once at final blit.
3. Implement **hemisphere ambient** lighting with optional **equirectangular HDR IBL** (`ambient_ibl.frag`).
4. Shade directional sun and attenuated point lights with **normalized Blinn-Phong specular + Schlick Fresnel** (`deferred_light.frag`).
5. Render a **procedural twilight/space `SkyDome`** masked behind geometry using unnormalized inverse-projected view rays (`skydome.vert/.frag`).

---

## 1. The Complete Deferred Lighting Frame

With the G-Buffer ready from Lesson 08, Lesson 09 adds an HDR lighting target (`scene_fbo_`, `GL_RGBA16F`) and three fullscreen passes:

```text
1. pass_geometry   -->  G-Buffer (Pos, NormalDepth, Diffuse, Specular)
2. pass_lighting
     a) ambient_ibl_shader     (NO blend: overwrites scene_fbo_ with ambient/IBL)
     b) deferred_light_shader  (GL_ONE, GL_ONE additive: directional Sun)
     c) deferred_light_shader  (GL_ONE, GL_ONE additive: each PointLight)
3. pass_skydome    -->  Writes linear sky ONLY where gPosition.w == 0.0
4. pass_final_blit -->  Reinhard tone map + gamma 2.2 encoding to backbuffer
```

Notice the critical difference between **Pass 2a** (blending disabled — initializes every pixel) and **Pass 2b/2c** (`glBlendFunc(GL_ONE, GL_ONE)` — linearly sums light contributions in HDR space).

---

## 2. Theory: Color Space, Linear HDR, & Tone Mapping

Monitors expect **sRGB (gamma-encoded)** colors (`≈ linear^(1/2.2)`). If you multiply light colors directly with sRGB textures, midtones turn muddy and bright highlights clip harsh white. Tessel follows the physically correct workflow:

1. **Decode to linear on read** (`ambient_ibl.frag` and `deferred_light.frag`):
   ```glsl
   vec3 albedo    = pow(max(texture(uDiffuseMap, vTexCoord).rgb, vec3(0.0)), vec3(2.2));
   vec3 specColor = pow(max(specRough.rgb, vec3(0.0)), vec3(2.2));
   vec3 lightLin  = pow(max(uLightColor.rgb, vec3(0.0)), vec3(2.2)) * uLightColor.a;
   ```
2. **Accumulate all lights in unbounded `RGBA16F` linear HDR** (values can safely exceed `1.0`, e.g., `2.5` or `9.0` near a glowing explosion).
3. **Tone map + gamma-encode EXACTLY ONCE** at final blit (`debug_quad.frag`):
   ```glsl
   vec3 toneMapAndGamma(vec3 hdr) {
       vec3 mapped = hdr / (hdr + vec3(1.0));          // Reinhard: [0, ∞) -> [0, 1)
       return pow(max(mapped, vec3(0.0)), vec3(1.0 / 2.2));
   }
   ```

That explains a crucial rule for the `SkyDome` shader: **`skydome.frag` must output linear radiance**, *never* tone-mapped sRGB — otherwise the sky gets tone-mapped twice and looks washed out!

---

## 3. Step-by-Step Shader Walkthrough

### Step 3.1: Hemisphere Ambient & Optional HDR IBL (`shaders/ambient_ibl.frag`)

First, empty background pixels exit immediately (`if (posSample.w == 0.0) discard;`) so Pass 3 (`skydome`) paints them cleanly.

When no external HDR environment map (`Newport`) is loaded, Tessel uses **hemisphere ambient**: surfaces facing up (`N.y = +1`) catch cool blue sky light, while undersides (`N.y = -1`) catch warm-dark ground bounce:

```glsl
float hemi = N.y * 0.5 + 0.5;
vec3 groundTint = vec3(0.18, 0.16, 0.22);
vec3 skyTint    = vec3(0.85, 0.92, 1.15);
vec3 hemiColor  = mix(groundTint, skyTint, hemi);
vec3 simpleAmb  = ambLin * hemiColor * albedo * 0.75 * ao;
```

Compare that with flat `0.2 * albedo`: hemisphere ambient immediately gives spheres, cylinders, and tori crisp 3D form even on their shadowed sides!

When an equirectangular HDR sky + irradiance pair *is* present (`uUseIBL != 0`), the shader switches to image-based lighting:
- Maps normal `N` to spherical UV via `dirToEquirectUV(d) = vec2(0.5 - atan(d.z, d.x) / (2π), acos(clamp(d.y, -1, 1)) / π)`.
- Samples diffuse irradiance from `uIrradianceMap`.
- Approximates glossy specular reflections using **Hammersley importance sampling** (`radicalInverseVdC` Van der Corput bit-reversal) selecting pre-blurred mip levels from `uSkyMap`.

### Step 3.2: Direct Sun & Point Lights (`shaders/deferred_light.frag`)

One shader handles both light types via `uLightType`:

- **Directional Sun (`uLightType == 0`):** `L = normalize(-uLightDir)`, `attenuation = 1.0`. (Shadow sampling arrives in Lesson 10; here `uUseShadows = 0`.)
- **Point Light (`uLightType == 1`):** Discards pixels beyond `uLightRadius` and applies a **smooth quadratic window attenuation** that hits exactly `0.0` at `dist == uLightRadius` (no harsh popping edge!):
  ```glsl
  float x = clamp(dist / uLightRadius, 0.0, 1.0);
  attenuation = (1.0 - x * x);
  attenuation *= attenuation;
  ```

For both light types, lighting combines energy-conserving diffuse Lambert + normalized Blinn-Phong specular + **Schlick Fresnel**:

```glsl
vec3 H = normalize(L + V);
float ndh = max(dot(N, H), 0.0);

vec3 diffuse  = (albedo / PI) * ndl;
float specNorm = (roughness + 2.0) / (8.0 * PI);
vec3 fresnel  = specColor + (vec3(1.0) - specColor) * pow(1.0 - max(dot(L, H), 0.0), 5.0);
vec3 specular = fresnel * specNorm * pow(ndh, roughness) * ndl;

vec3 result = (diffuse + specular) * lightLin * attenuation * shadow;
FragColor = vec4(result, 1.0);
```

Notice how `specNorm = (roughness + 2.0) / (8.0 * PI)` scales highlights brighter as they tighten (high `roughness`), matching real physical energy conservation.

### Step 3.3: Procedural `SkyDome` (`shaders/skydome.vert` & `shaders/skydome.frag`)

Instead of drawing a physical sphere around the camera, `skydome` draws a **fullscreen triangle** that reconstructs the world view ray for every background pixel (`gPosition.w == 0.0`):

```glsl
// skydome.vert
void main() {
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vTexCoord = pos;
    vec2 ndc = pos * 2.0 - 1.0;
    vec4 viewDir = uInvProjection * vec4(ndc, -1.0, 1.0);
    viewDir = vec4(viewDir.xy, -1.0, 0.0);
    vRayDir = (uInvView * viewDir).xyz;  // INTENTIONALLY NOT normalized!
    gl_Position = vec4(ndc, 0.9999, 1.0);
}
```

**Why must `vRayDir` NOT be normalized in `skydome.vert`?**
Because a fullscreen triangle spans far past the edges of the screen (`NDC = (+3, -1)` and `(-1, +3)`). Interpolating *unnormalized* rays preserves exact perspective linearity across every pixel; normalizing in the **vertex** shader curves rays across the triangle and warps the horizon! `skydome.frag` calls `vec3 d = normalize(vRayDir);` per pixel instead.

Inside `skydome.frag`:
- If `posSample.w > 0.0`, it calls `discard;` so foreground geometry is never overwritten.
- If no HDR map is bound, it blends `nadir`, `horizon`, and `zenith` colors based on `d.y` and adds a subtle glowing horizon band (`exp(-abs(d.y) * 14.0) * 0.18`).

### Step 3.4: Renderer Integration (`deferred_renderer.hpp/.cpp`)

Lesson 09 adds:
- `DirectionalLight` and `RenderSettings` (`debug_view = DebugView::Final`, `ibl_enabled`, `skydome_enabled`, `exposure`, `ambient`, `sun`).
- `submit_point_light(const PointLight& light)` clearing `point_lights_` every frame inside `begin_frame()`.
- `scene_fbo_` (`GL_RGBA16F`) resized inside `DeferredRenderer::resize()`.

Here is the exact texture-binding and draw sequence inside `DeferredRenderer::pass_lighting()`:

```cpp
// 1. Ambient / IBL base pass (no blending — overwrites scene_fbo_)
ambient_ibl_shader_.bind();
for (int i = 0; i < 4; ++i) {
    glActiveTexture(GL_TEXTURE0 + i);
    glBindTexture(GL_TEXTURE_2D, gbuffer_.color_texture(i));
}
glActiveTexture(GL_TEXTURE4);
glBindTexture(GL_TEXTURE_2D, can_ibl ? sky_tex->id() : assets.white_texture().id());
glActiveTexture(GL_TEXTURE5);
glBindTexture(GL_TEXTURE_2D, can_ibl ? irr_tex->id() : assets.white_texture().id());
glDrawArrays(GL_TRIANGLES, 0, 3);

// 2. Additive direct lighting passes (GL_ONE, GL_ONE)
glEnable(GL_BLEND);
glBlendFunc(GL_ONE, GL_ONE);
deferred_light_shader_.bind();
// Bind G-Buffer attachments 0..3 (plus shadow map in Lesson 10)
deferred_light_shader_.set_int("uLightType", 0);   // Directional sun
deferred_light_shader_.set_vec3("uLightDir", settings_.sun.direction);
deferred_light_shader_.set_vec4("uLightColor", settings_.sun.color);
glDrawArrays(GL_TRIANGLES, 0, 3);

deferred_light_shader_.set_int("uLightType", 1);   // Local point lights
for (const auto& light : point_lights_) {
    deferred_light_shader_.set_vec3("uLightPos", light.position);
    deferred_light_shader_.set_vec4("uLightColor", light.color);
    deferred_light_shader_.set_float("uLightRadius", light.radius);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
glDisable(GL_BLEND);
```

Notice how each light is **one** `glDrawArrays(GL_TRIANGLES, 0, 3)` fullscreen pass without changing vertex buffers or mesh bindings — demonstrating why deferred rendering scales cleanly to dozens of lights.

---

## 4. Pitfalls & Edge Cases Avoided

- **Double tone-mapping the sky:** `skydome.frag` emits linear HDR radiance so `debug_quad.frag` applies Reinhard + gamma once for the whole image.
- **Warped skybox rays on the fullscreen triangle:** Leaving `vRayDir` unnormalized in `skydome.vert` and normalizing in `skydome.frag` keeps equirectangular maps and the horizon line geometrically exact.
- **Point light popping at `uLightRadius`:** `(1 - (d/R)^2)^2` reaches both value `0` and slope `0` smoothly at `d = R`.
- **Back-facing or grazing lighting cost:** `if (ndl <= 0.0) discard;` skips specular math entirely on faces pointing away from the light.
- **Forgetting `glDisable(GL_BLEND)` after lighting:** Restoring blend state before `pass_skydome` prevents sky radiance from adding onto cleared buffer colors.

---

## 5. Putting It Together (`src/main.cpp` & Verification)

Lesson 09's `src/main.cpp` renders the same `Floor`, `Cube`, `Sphere`, and `Torus` scene as Lesson 08, now illuminated in linear HDR by the directional sun, hemisphere ambient, and the procedural twilight SkyDome (`F6` toggles back to the 2×2 G-Buffer split view so you can compare raw attributes vs. final lit output).

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel --headless-smoke
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- Verifies all 4 reflected engine components are registered in `TypeRegistry` and case-insensitive `MaterialLibrary` lookup works.
- `--headless-smoke` verifies all 6 shaders (geometry, ambient/IBL, deferred light, skydome, final blit) compile and render 3 frames with zero OpenGL errors.

---

## 6. Hands-On Exercises

1. **Orbiting point lights:** Spawn 8–12 entities with `PointLightComponent` orbiting the center torus in `src/main.cpp`, vary their colors, and verify deferred rendering handles them effortlessly.
2. **ACES filmic tone mapping:** Replace Reinhard (`hdr / (hdr + 1.0)`) in `debug_quad.frag` with the Narkowicz ACES curve and compare highlight roll-off on the cyan sphere and orange torus.
3. **Procedural sun disc:** Add a glowing sun spot in `skydome.frag` using `pow(max(dot(d, normalize(-uSunDir)), 0.0), 128.0)`.
