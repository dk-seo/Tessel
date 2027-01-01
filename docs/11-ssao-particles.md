# Lesson 11 — SSAO, Bilateral Blur, 2D Sprites, & Additive Particles

- **Branch**: `tutorial-11-ssao-particles`
- **Previous**: [Lesson 10 — Exponential Shadow Maps (ESM)](10-esm-shadows.md)
- **Next**: [Lesson 12 — Dear ImGui Editor Overlay](12-imgui-editor.md)
- **Prerequisites**: Lesson 10, G-Buffer layout, separable blur, alpha vs. additive blending.

## Learning Objectives
1. Compute **Screen-Space Ambient Occlusion (SSAO)** directly from the G-Buffer using 20 hash-rotated spiral taps (`ssao.frag`).
2. Denoise SSAO **without bleeding across silhouettes or corners** using a **2-pass edge-preserving bilateral blur** (`bilateral_blur.frag`).
3. Render alpha-blended **2D sprite sheets** (`sprite2d.vert/.frag`).
4. Build camera-billboarded **additive particles** with **G-Buffer view-depth occlusion** (`particle.vert/.frag`) so particles behind walls disappear cleanly.
5. Shut down all 11 shaders and 7 framebuffers safely before destroying the OpenGL context.

---

## 1. Where SSAO, Sprites, & Particles Fit in the Frame

Lesson 11 completes Tessel's **full 8-pass deferred renderer** (`DeferredRenderer::render()`):

```text
1. pass_geometry    --> G-Buffer (Pos, NormalDepth, Diffuse, Specular)
2. pass_ssao        --> ssao_fbo_ -> bilateral H (ssao_temp_fbo_) -> bilateral V (ssao_blur_fbo_)
3. pass_shadow      --> shadow_fbo_ -> gaussian H -> gaussian V (shadow_blur_fbo_)
4. pass_lighting    --> Ambient/IBL multiplied by AO! + Additive Sun/Point lights
5. pass_skydome     --> Procedural or HDR sky on background pixels (gPosition.w == 0)
6. pass_final_blit  --> Reinhard tone map + gamma 2.2 to screen backbuffer
7. pass_sprites     --> Alpha-blended 2D sprite overlays (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)
8. pass_particles   --> Additive billboard glow (GL_SRC_ALPHA, GL_ONE) + G-Buffer depth test
```

Notice `pass_ssao` runs **before** `pass_lighting` so `ambient_ibl.frag` multiplies occlusion *only* into **ambient/IBL light** — never darkening direct sunlight hits (which are already shadowed by ESM!).

---

## 2. Theory: Alchemy-Style G-Buffer SSAO (`shaders/ssao.frag`)

Ambient occlusion asks: *"How much of the hemisphere above surface point `P` (with normal `N`) is blocked by nearby geometry?"* Crevices, floor-wall seams, and the base of a cube resting on a floor become softly darkened — grounding objects visually.

For each foreground pixel (`posSample.w != 0.0`), `ssao.frag` samples `AO_N = 20` neighbors arranged along a spiral:

1. **Per-pixel hash rotation (`phi`):** Using the exact same 20 offsets at every pixel causes ugly banding rings. Rotating the spiral by a fast integer hash trades low-frequency banding for high-frequency noise that blurs away effortlessly:
   ```glsl
   ivec2 frag = ivec2(gl_FragCoord.xy);
   float phi = float((30 * (frag.x ^ frag.y)) + (10 * frag.x * frag.y));
   ```
2. **Depth-scaled search radius (`h`):** A constant world radius (`uRangeOfInfluence`) occupies fewer screen pixels far from the camera, so we scale UV radius inversely by linear view depth `d`:
   ```glsl
   float alpha = (float(i) + 0.5) / n;
   float h = clamp(alpha * uRangeOfInfluence / d, 0.0005, 0.15);
   float theta = 2.0 * PI * alpha * (7.0 * n / 9.0) + phi;
   ```
3. **Occlusion contribution:** For each valid neighbor `Pi` (`sPos.w != 0.0`), let `omegai = Pi - P`:
   ```glsl
   float lenSq = max(cSq, dot(omegai, omegai));
   S += (max(dot(N, omegai) - delta * di, 0.0) * heavisideStep(uRangeOfInfluence - length(omegai))) / lenSq;
   ```
   - `dot(N, omegai)` measures whether the neighbor lies *above* the tangent plane (occluding the hemisphere).
   - `- delta * di` adds a tiny depth bias preventing flat surfaces from self-occluding.
   - `heavisideStep(R - |omegai|)` cuts off distant background walls so they do not cast false AO halos.
   - `max(cSq, dot(omegai, omegai))` prevents division-by-zero when sampling adjacent pixels.
4. **Contrast curve:**
   ```glsl
   S *= (2.0 * PI * c / n);
   float A = clamp(1.0 - uScaleFactor * S, 0.0, 1.0);
   A = pow(A, uContrast);
   ```

---

## 3. Theory: Bilateral vs. Gaussian Blur (`shaders/bilateral_blur.frag`)

Raw SSAO is intentionally noisy. If you denoise it with Lesson 10's **Gaussian blur**, dark AO from a wall bleeds right across the silhouette edge onto a bright distant background!

A **bilateral blur** multiplies **three** weights per tap:

```text
w = spatialW(distance)  ×  depthW(Δdepth)  ×  normalW(dot(N_center, N_sample))
```

```glsl
float spatialW = exp(-float(i * i) / twoSigmaSSq);
float dDiff = sampleND.w - centerD;
float depthW = exp(-(dDiff * dDiff) / twoSigmaDSq);
float normalW = max(dot(centerN, sampleND.xyz), 0.0);

float w = spatialW * depthW * normalW;
sum += sampleColor * w;
weightSum += w;
```

- When a neighbor lies on the **same flat surface** (`dDiff ≈ 0`, `dot(N, N) ≈ 1`), all three weights are high → smooth denoising!
- When a neighbor jumps across a **depth silhouette** (`dDiff` large), `depthW` drops exponentially to `0` → razor-sharp edges!
- When a neighbor sits across a **90° wall/floor corner** (`dot(N, N) = 0`), **`normalW` drops to exactly `0.0`** — notice we intentionally have **no** positive floor (like `max(..., 0.1)`) so perpendicular surfaces never smear occlusion across each other!
- If every neighbor gets rejected (`weightSum == 0.0`), the fallback returns `centerColor` unchanged.

---

## 4. 2D Sprite Sheets & Depth-Occluded Particles

### 4.1 Sprite Sheet Atlases (`shaders/sprite2d.vert` & `shaders/sprite2d.frag`)

Sprites draw with standard alpha blending (`glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)`) and slice a grid texture atlas of `uRows × uCols` using `uIndex`:

```glsl
int col = uIndex % cols;
int row = (uIndex / cols) % rows;
vec2 cellSize = vec2(1.0 / float(cols), 1.0 / float(rows));
vec2 uv = vec2(
    (float(col) + vTexCoord.x) * cellSize.x,
    (float(row) + vTexCoord.y) * cellSize.y
);
```

Pixels with `tex.a < 0.05` call `discard;` to keep transparent cutouts clean.

### 4.2 Camera-Billboarded Additive Particles (`shaders/particle.vert` & `shaders/particle.frag`)

Instead of orienting particle quads manually on the CPU, `particle.vert` builds every **camera-facing billboard** straight in the vertex shader using the camera's `right` and `up` axes:

```glsl
vec3 worldPos = uCenter + (uCameraRight * aPosition.x + uCameraUp * aPosition.y) * uSize;
vec4 viewPos = uView * vec4(worldPos, 1.0);
vTexCoord = aTexCoord;
vViewDepth = -viewPos.z;
gl_Position = uProjection * viewPos;
```

In `pass_particles()`, we enable **additive blending** (`glBlendFunc(GL_SRC_ALPHA, GL_ONE)`) so overlapping sparks brighten naturally into fiery glows without order-dependent sorting!

#### The Subtle Depth-Occlusion Problem (And Fix!)
Because `pass_particles()` runs **after `pass_final_blit()`** onto the default framebuffer (whose depth buffer was cleared during the fullscreen blit), hardware `GL_DEPTH_TEST` cannot see the 3D scene's depth anymore! Without a software check, particles would draw *straight through solid stone pillars and walls*.

Tessel solves this cleanly by binding `gPosition` (`uGPosition`) and `gNormalDepth` (`uGNormalDepth`) and comparing linear view depth right in `particle.frag`:

```glsl
void main() {
    vec2 screenUV = gl_FragCoord.xy / max(uScreenSize, vec2(1.0));
    vec4 gPos = texture(uGPosition, screenUV);
    if (gPos.w > 0.5 && vViewDepth > texture(uGNormalDepth, screenUV).w) {
        discard;
    }
    vec4 tex = texture(uTexture, vTexCoord);
    FragColor = vec4(tex.rgb * uColor.rgb, tex.a * uColor.a);
}
```

If a solid pixel exists at `screenUV` (`gPos.w > 0.5`) and it is *closer* to the camera than the particle fragment (`vViewDepth > sceneViewDepth`), the particle fragment is discarded!

#### Linear Alpha Fade (`Particle::initial_alpha`)
Watch out for a classic particle bug: writing `p.color.a *= life / max_life;` inside `update_particles(dt)` compounds exponentially and vanishes differently at 30 FPS vs. 120 FPS! Tessel saves `p.initial_alpha = color.a` on spawn and computes:

```cpp
p.color.a = p.initial_alpha * std::max(0.0f, p.life / std::max(p.max_life, 0.001f));
```

#### Particle Burst & Update Loop (`deferred_renderer.cpp`)

When a game calls `renderer.spawn_particle_burst(center, color, count)`, each particle gets a randomized upward-biased velocity hemisphere (`std::abs(dist(rng)) + 0.2f`), lifetime between `0.35s` and `0.75s`, and uniform size `0.45f`. Every simulation tick, `update_particles(dt)` integrates gravity and prunes expired particles:

```cpp
void DeferredRenderer::update_particles(f32 dt) {
    for (auto& p : particles_) {
        p.position += p.velocity * dt;
        p.velocity.y -= 6.5f * dt;
        p.life -= dt;
        p.color.a = p.initial_alpha * std::max(0.0f, p.life / std::max(p.max_life, 0.001f));
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(),
                                    [](const Particle& p) { return p.life <= 0.0f; }),
                     particles_.end());
}
```

And inside `pass_particles()`, notice we restore active texture unit `GL_TEXTURE0` after binding `gPosition` (`unit 1`) and `gNormalDepth` (`unit 2`) so subsequent rendering always starts from a clean texture-unit state.

---

## 5. Pitfalls & Edge Cases Avoided

- **Gaussian blur bleeding AO across walls:** Solved by the 3-factor bilateral blur with no artificial floor on `normalW`.
- **Particles shining through opaque pillars:** Solved by sampling `gNormalDepth.w` in `particle.frag` and discarding occluded fragments.
- **Compounding particle alpha fade:** Solved by storing `Particle::initial_alpha`.
- **Frame-rate-dependent particle burst physics:** Driven by `dt` with gravity `p.velocity.y -= 6.5f * dt` and dead-particle pruning via erase-remove.
- **Unfreed GL resources:** `DeferredRenderer::shutdown()` explicitly destroys `quad_mesh_`, `empty_vao_`, all **11** shader programs, and all **7** FBOs before `window.shutdown()`.

---

## 6. Putting It Together (`src/main.cpp` & Verification)

Lesson 11's `src/main.cpp` renders the scene with **both** soft ESM shadows and bilateral-blurred SSAO active, spawns a 24-particle golden burst above the cyan sphere (`renderer.spawn_particle_burst({0.0f, 2.2f, 0.0f}, ...)`), updates particles every tick, and supports **`F6`** (G-Buffer), **`F7`** (raw ESM), **`F8`** (blurred ESM), and **`F9`** (shader hot-reload).

### Build & Run
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure -V
./build/Tessel --headless-smoke
./build/Tessel
```

### Automated Tests (`tests/test_main.cpp`)
- Verifies all 4 reflected engine components are registered and case-insensitive `MaterialLibrary` lookup works.
- `--headless-smoke` verifies all 11 shaders and 7 FBOs compile, execute, and shut down cleanly with zero OpenGL errors.

---

## 7. Hands-On Exercises

1. **SSAO debug shortcut:** Bind **`F5`** in `src/main.cpp` to toggle `DebugView::SSAO` (already implemented as mode `4` in `shaders/debug_quad.frag`!) and inspect how tight contact occlusion looks under the cube, sphere, and torus.
2. **Soft particles:** Replace the hard `discard` in `particle.frag` with a smooth depth fade: `float fade = clamp((sceneDepth - vViewDepth) * 1.5, 0.0, 1.0);` so particles blend softly where they intersect the floor.
3. **Half-resolution SSAO:** Render `ssao_fbo_` at `(width_/2, height_/2)` to cut SSAO fill-rate cost by 4× while keeping the bilateral blur edge-aware.
