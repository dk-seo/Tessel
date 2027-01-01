# Lesson 10 — Exponential Shadow Maps (ESM) & Separable Gaussian Blur

- **Branch**: `tutorial-10-esm-shadows`
- **Previous**: [Lesson 09 — Deferred Lighting & SkyDome](09-lighting-skydome.md)
- **Next**: [Lesson 11 — SSAO, Bilateral Blur, & Particles](11-ssao-particles.md)
- **Prerequisites**: Lesson 09, orthographic projection matrices, IEEE-754 floating-point range, separable convolution.

## Learning Objectives
1. Understand why standard depth shadow maps produce hard jagged edges and **cannot** be linearly blurred.
2. Derive **Exponential Shadow Maps (ESM)** so occluder and receiver depths factor apart multiplicatively.
3. Prevent IEEE-754 float32 overflow (`exp(88.72) = Inf`) by clamping `esm_exponent` to **`[5.0, 80.0]`**.
4. Implement a **2-pass separable Gaussian fragment blur** (`gaussian_blur.frag`) compatible with macOS OpenGL 4.1 Core (no compute shaders required).
5. Inspect raw and blurred shadow maps interactively using **`F7`** and **`F8`**.

---

## 1. Why Standard Shadow Maps Cannot Be Blurred

In a classic shadow map, the GPU compares a pixel's light-space depth `d_r` (receiver) against the stored closest depth `d_o` (occluder) using a discontinuous step function:

```text
shadow(d_o, d_r) = 1.0  if d_o >= d_r  (lit)
                 = 0.0  if d_o <  d_r  (in shadow)
```

If you try to soften jagged shadow edges by blurring the depth texture `d_o` directly, **it fails mathematically**:

```text
average( step(d_o >= d_r) )   !=   step( average(d_o) >= d_r )
```

Averaging depths blends background distance (`160`) with foreground occluder distance (`20`) into `90`, producing completely wrong shadow boundaries!

---

## 2. Theory: The Exponential Shadow Map (ESM) Trick

**Exponential Shadow Maps** approximate the discontinuous step function with a smooth, **separable** exponential curve parameterized by a sharpness constant `c = uESMExponent`:

```text
shadow(d_o, d_r) ≈ clamp( exp( c * (d_o - d_r) ), 0.0, 1.0 )
                 = clamp( exp(c * d_o) * exp(-c * d_r), 0.0, 1.0 )
```

Look at what happened when we factored out `exp(-c * d_r)`:
- **At shadow-map render time:** We only know `d_o` — so we store **`exp(c * d_o)`** in a single-channel `GL_R32F` texture!
- **Because `exp(c * d_r)` is constant across the filter kernel**, linear filtering *is* mathematically valid:

```text
sum_i( w_i * exp(c * d_o,i) ) * exp(-c * d_r)  =  sum_i( w_i * exp(c * (d_o,i - d_r)) )
```

That gives us **hardware bilinear filtering + fast Gaussian blur** for soft, penumbra-like shadows in a single shadow-map lookup!

### Critical Safety Bound: IEEE-754 Float32 Overflow!

Normalized light-space depth lies in `[0.0, 1.0]`. What is the largest finite value a 32-bit `float` (`GL_R32F`) can hold?

```text
FLT_MAX ≈ 3.4028 × 10^38
ln(FLT_MAX) ≈ 88.7228
```

If `uESMExponent` is `100.0`, then at the far plane (`d_o = 1.0`), `exp(100.0)` overflows to **`+Inf`**, and `Inf * 0.0` produces **`NaN` black squares** when blurred!

That is why `DeferredRenderer::pass_shadow()` clamps `esm_exponent` strictly to **`[5.0, 80.0]`**:
- `exp(80.0) ≈ 5.54 × 10^34` — roughly 6,000× below `FLT_MAX`, leaving plenty of headroom for Gaussian blur accumulation!
- Note also the clear color: `glClearColor(std::exp(settings_.esm_exponent), 0.0f, 0.0f, 1.0f)` initializes empty sky pixels in the shadow map to the far plane (`d_o = 1.0`), so nothing outside geometry accidentally casts shadows.

---

## 3. Step-by-Step Pipeline & Shader Walkthrough

```text
1. pass_shadow (shadow_size_ = 1024 × 1024)
   ├── shadow_fbo_       (GL_R32F + depth): esm_depth.vert/.frag writes exp(c * d_o)
   ├── shadow_temp_fbo_  (GL_R32F):         gaussian_blur.frag   horizontal (1, 0)
   └── shadow_blur_fbo_  (GL_R32F):         gaussian_blur.frag   vertical   (0, 1)

2. pass_lighting (deferred_light.frag, uLightType == 0)
   └── Reads shadow_blur_fbo_ in computeESMShadow(worldPos)
```

### Step 3.1: Light-Space Depth Pass (`shaders/esm_depth.vert` & `shaders/esm_depth.frag`)

Because the sun is infinitely far away, `pass_shadow()` builds an **orthographic** frustum centered on the scene:

```cpp
out_near = 1.0f;
out_far = 160.0f;
const Vec3 light_pos = -sun_dir * 60.0f + Vec3{0.0f, 8.0f, 0.0f};
const Vec3 up = (std::abs(sun_dir.y) > 0.99f) ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};
out_light_view = glm::lookAt(light_pos, Vec3{0.0f, 8.0f, 0.0f}, up);
out_light_proj = glm::ortho(-50.0f, 50.0f, -50.0f, 50.0f, out_near, out_far);
```

Notice the `std::abs(sun_dir.y) > 0.99f` guard: when the sun shines straight down, using `(0, 1, 0)` as `up` would collapse `lookAt` into `NaN`!

Inside `esm_depth.vert` / `esm_depth.frag`:

```glsl
// esm_depth.vert
vec4 lightViewPos = uLightView * uModel * vec4(aPosition, 1.0);
vLightDepth = -lightViewPos.z;
gl_Position = uLightProjection * lightViewPos;

// esm_depth.frag
float normalizedDepth = clamp((vLightDepth - uNear) / max(uFar - uNear, 0.001), 0.0, 1.0);
float esm = exp(uExponent * normalizedDepth);
FragColor = vec4(esm, 0.0, 0.0, 1.0);
```

Using **linear** view-space depth (`-lightViewPos.z`) instead of non-linear clip-space depth gives uniform shadow precision across the entire frustum.

### Step 3.2: 2-Pass Separable Gaussian Fragment Blur (`shaders/gaussian_blur.frag`)

A 2D Gaussian kernel of radius `R = 4` (`9×9` window) normally takes **81 texture fetches per pixel**. Because the 2D Gaussian factors into `G(x, y) = G(x) · G(y)`, running a horizontal pass followed by a vertical pass drops the cost from `O((2R+1)²)` to **`O(2·(2R+1))`** — only **18 fetches per pixel**!

```glsl
float sigma = max(float(uRadius) * 0.5, 1.0);
float twoSigmaSq = 2.0 * sigma * sigma;

vec4 sum = vec4(0.0);
float weightSum = 0.0;

int radius = clamp(uRadius, 1, 16);
for (int i = -radius; i <= radius; ++i) {
    vec2 offset = uDirection * uTexelSize * float(i);
    vec2 uv = vTexCoord + offset;
    float w = exp(-float(i * i) / twoSigmaSq);
    sum += texture(uInputMap, uv) * w;
    weightSum += w;
}

FragColor = (weightSum > 0.0) ? (sum / weightSum) : texture(uInputMap, vTexCoord);
```

- **Why fragment passes instead of compute shaders?** Compute shaders require OpenGL 4.3, which is unavailable on macOS (capped at OpenGL 4.1 Core). Two fullscreen triangle fragment passes run identically on macOS, Linux, and Windows.
- **No manual `[0.001, 0.999]` UV clamp needed:** The shadow FBO attachments are created with `clamp_to_edge = true` (`GL_CLAMP_TO_EDGE`), so the hardware clamps edge samples cleanly without biasing border coordinates.

### Step 3.3: Receiver Visibility Test (`computeESMShadow` in `shaders/deferred_light.frag`)

```glsl
float computeESMShadow(vec3 worldPos) {
    vec4 lightViewPos = uLightView * vec4(worldPos, 1.0);
    vec4 clipPos = uLightProjection * lightViewPos;
    vec3 ndc = clipPos.xyz / max(clipPos.w, 0.0001);
    vec2 uv = ndc.xy * 0.5 + 0.5;

    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || ndc.z > 1.0 || ndc.z < -1.0) {
        return 1.0;  // Outside shadow frustum = fully lit
    }

    float receiverDepth = clamp((-lightViewPos.z - uShadowNear) / max(uShadowFar - uShadowNear, 0.001), 0.0, 1.0);
    float occluderExp = texture(uShadowMap, uv).r;
    float receiverExp = exp(-uESMExponent * receiverDepth);
    return clamp(occluderExp * receiverExp, 0.0, 1.0);
}
```

### Step 3.4: Inspecting Raw vs. Blurred ESM (`F7` / `F8`)

Because `shadow_fbo_` stores `exp(c * d)` (numbers up to `5.5e34`), displaying it directly would look solid white! In `shaders/debug_quad.frag`, modes `2` (`F7` raw) and `3` (`F8` blurred) invert the exponential with `log(esm) / uESMExponent` to map back into visible `[0, 1]` grayscale depth:

```glsl
float esm = max(texture(uBlurredShadowMap, vTexCoord).r, 1.0);
float d = clamp(log(esm) / max(uESMExponent, 0.001), 0.0, 1.0);
FragColor = vec4(vec3(d), 1.0);
```

---

## 4. Pitfalls & Edge Cases Avoided

- **Float32 overflow when `c > 88.7`:** Clamped to `[5.0, 80.0]` in `pass_shadow()`.
- **Sun pointing straight down causing `lookAt` NaN:** Switches `up` vector to `(0, 0, 1)` when `abs(sun_dir.y) > 0.99f`.
- **Objects outside the `[-50, 50]` ortho box casting false shadows:** Bounds check in `computeESMShadow()` returns `1.0` (lit).
- **Light leaking near sharp edges:** A known ESM artifact when `c` is too small; raising `esm_exponent` (up to `80.0`) tightens contact shadows.

---

## 5. Putting It Together (`src/main.cpp` & Verification)

Lesson 10's `src/main.cpp` adds keyboard shortcuts **`F7`** (toggle raw ESM shadow map) and **`F8`** (toggle Gaussian-blurred ESM shadow map) alongside **`F6`** (G-Buffer 2×2) and **`F9`** (live GLSL shader hot-reload).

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
- `--headless-smoke` verifies all shadow FBOs (`GL_R32F`), `esm_depth`, and `gaussian_blur` shaders compile and execute cleanly with zero OpenGL errors.

---

## 6. Hands-On Exercises

1. **Observe float32 overflow:** Temporarily raise the clamp ceiling in `pass_shadow()` to `120.0f` and press `F8` to see `Inf`/`NaN` artifacts appear where `exp(120)` overflows `GL_R32F`.
2. **Tighter shadow frustum:** Shrink `glm::ortho(-50, 50, ...)` to `(-20, 20, ...)` and observe the sharper shadow texel density across the floor objects.
3. **Adjustable blur radius:** Expose `shadow_blur_radius` in `RenderSettings` and try values `2`, `4`, and `8` in real time.
