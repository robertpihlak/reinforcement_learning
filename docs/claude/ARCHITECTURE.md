# How the Engine Works

This document explains how the code in `src/` is organized and how it runs: which class
does what, who owns what, what happens every frame, and how to extend it.

- The **maths** (vectors, matrices, projection, lighting) is explained in [ENGINE.md](ENGINE.md).
- The **C++ choices** (values vs references vs pointers, destructors, ownership, `const`,
  copying and moving) are explained in [CPP_GUIDE.md](CPP_GUIDE.md).
- The **plan** for the RL project built on top of this is in [RL_ROADMAP.md](RL_ROADMAP.md).

The source files contain almost no comments on purpose. This document is where the
explanations live.

---

## 1. The big picture

### 1.1 Folder layout

```
opengl/
├─ CMakeLists.txt            build definition (one target per layer)
├─ external/                 third-party code, never edited
│  ├─ glad/                  OpenGL function loader
│  ├─ glfw/                  window, context, input (prebuilt DLL)
│  ├─ glm/                   maths
│  ├─ imgui/                 debug UI
│  └─ stb/                   image loading
├─ content/                  data loaded at runtime
│  ├─ models/                .obj files
│  ├─ shaders/               lit.vs/.fs, unlit.vs/.fs
│  └─ textures/
└─ src/
   ├─ engine/                reusable: knows nothing about this specific program
   │  ├─ core/               window.h/.cpp, input.h/.cpp
   │  ├─ graphics/           camera, shader, mesh, texture, renderer
   │  ├─ assets/             obj_loader, asset_cache
   │  └─ scene/              scene (Transform, Material, Light, Object, Scene)
   └─ sandbox/               the program you run
      ├─ main.cpp
      ├─ sandbox.h/.cpp      owns everything, runs the frame loop
      └─ ui/overlay.h/.cpp   the ImGui panel
```

### 1.2 Who may include whom

```
              sandbox
             /   |    \
        engine  imgui  (later: sim)
           |
   glad · glfw · glm · stb
```

| Layer | May use | Must never use |
|---|---|---|
| `engine/` | glad, glfw, glm, stb, other `engine/` files | `sandbox/`, ImGui |
| `sandbox/` | `engine/`, ImGui | — |
| `sim/` (planned) | glm only | anything with GL, GLFW or ImGui |

Inside `engine/`, dependencies also only point "down":

```
scene ──► (Mesh, Texture as forward declarations only)
graphics/renderer ──► scene, camera, shader, mesh, texture
assets ──► graphics/mesh, graphics/texture
core ──► nothing in engine
```

`Window` doesn't know the camera exists, `Camera` doesn't know about keys, and `Renderer`
doesn't know about ImGui. **All wiring between classes happens in `Sandbox`.**

### 1.3 Build targets

`CMakeLists.txt` defines one target per library and per layer:

| Target | Type | Contents | Links |
|---|---|---|---|
| `glad` | static lib | `external/glad/src/glad.c` | |
| `glfw` | imported DLL | `external/glfw/lib/` | |
| `glm`, `stb` | header-only | include paths | |
| `imgui` | static lib | ImGui core + GLFW/OpenGL3 backends | glfw |
| `engine` | static lib | every `.cpp` under `src/engine/` | glad, glfw, glm, stb |
| `sandbox` | executable | every `.cpp` under `src/sandbox/` | engine, imgui |

- Source files are found automatically (`GLOB_RECURSE ... CONFIGURE_DEPENDS`). Adding a
  `.cpp` needs no CMake edit.
- `src/` is the include root, so includes always name their layer:
  `#include "engine/graphics/mesh.h"`.
- `GLFW_INCLUDE_NONE` is defined for everything that links `glfw`, so GLFW never pulls in
  the system OpenGL header. That makes the include order of glad and GLFW irrelevant.
- The layer rules are enforced by linking. `engine` doesn't link `imgui`, so an ImGui
  include inside `engine/` fails to compile.
- `sim`, `sim_test` and `pushbox` targets are already defined for the roadmap and appear
  automatically once their source files exist.

**Run the program from the project root** (`./build/sandbox.exe`). All `content/` paths
are relative to the working directory.

---

## 2. The life of the program

Every run has three phases:

```
STARTUP     once            create window, load models/shaders/textures, build the scene
FRAME LOOP  ~60× a second   read input → change the world → draw it → show it
SHUTDOWN    once            free everything, in reverse order of creation
```

### 2.1 Call tree

```
main()
└─ Sandbox
   ├─ Sandbox()                    stores the window size and title; can't fail
   │
   ├─ init()                       STARTUP
   │   ├─ window.init()            GLFW, OS window, OpenGL context, glad
   │   ├─ input.attach(window)     scroll callback, sticky keys
   │   ├─ loadScene()
   │   │   ├─ assets.loadMesh() ×3     .obj → MeshData → GPU buffers
   │   │   ├─ assets.loadTexture()     .jpg → GPU texture
   │   │   └─ scene.spawn() ×3         place Plane, Cube, Bean
   │   ├─ renderer.init(cube)      compile + link both shaders, enable depth test
   │   ├─ overlay.init(window)     ImGui context + backends
   │   └─ setUiMode(false)         capture the mouse for flying
   │
   ├─ run()                        FRAME LOOP, until the window should close
   │   ├─ window.beginFrame()      poll OS events, measure dt, set viewport
   │   ├─ input.update()           key states, mouse delta, scroll for this frame
   │   ├─ handleInput()            what the keys MEAN: quit, fullscreen, UI mode, fly
   │   ├─ update(dt)               advance the world (empty for now)
   │   ├─ draw()
   │   │   ├─ renderer.draw()      clear, draw every object, draw the light marker
   │   │   └─ overlay.*            ImGui panel on top
   │   └─ window.endFrame()        swap buffers: show the frame
   │
   └─ ~Sandbox()                   SHUTDOWN: members destroyed bottom → top
```

### 2.2 Why startup happens in this order

| Step | Must come after | Reason |
|---|---|---|
| `window.init()` | — | Creates the OpenGL context. **No `gl*` call is valid before this.** |
| `input.attach()` | window | Needs the `GLFWwindow*` to register callbacks. |
| `loadScene()` | window | Uploads meshes and textures to the GPU. |
| `renderer.init()` | `loadScene()` | Receives the cube mesh to draw as the light marker. |
| `overlay.init()` | `input.attach()` | ImGui's GLFW backend *wraps* the callbacks that already exist. If ImGui went first, Input's scroll callback would replace ImGui's instead of being chained behind it. |
| `setUiMode()` | overlay | Tells ImGui whether it may use the mouse. |

### 2.3 Why shutdown happens in the right order automatically

C++ constructs members **top to bottom** in declaration order and destroys them **bottom
to top**. `Sandbox` declares:

```cpp
Window     window;      // destroyed LAST:  glfwTerminate, the GL context dies
Input      input;
Camera     camera;
AssetCache assets;      // glDeleteBuffers / glDeleteTextures for every mesh and texture
Scene      scene;
Renderer   renderer;    // glDeleteProgram for both shaders
Overlay    overlay;     // destroyed FIRST: ImGui backend shutdown
bool       uiMode;
```

Everything that frees GPU memory sits below `window`, so it's destroyed while the
context still exists. **Reordering these members changes the shutdown order.** Moving
`assets` above `window` would make it call `glDelete*` after the context is gone.

The same reason is why there are **no global variables**. Globals are destroyed after
`main()` returns, which is after `window` has been destroyed.

---

## 3. Patterns used everywhere

### 3.1 Two-phase initialization

Every class that touches the OS or the GPU works like this:

```
constructor   stores settings only; cannot fail; makes no GL calls
init()        acquires resources; returns false on failure
destructor    releases ONLY what init() actually acquired
```

The reasons:
- A constructor can't return `false`, but loading a file or creating a window can fail.
- Plain members are constructed *before* `Sandbox::init()` runs, which is before any
  OpenGL context exists. So constructors must not touch GL.
- If `init()` fails halfway, the destructor still runs. Guards like `if (window)`,
  `if (id)` and `if (initialized)` make it undo only the steps that happened.

| Class | init | Acquires |
|---|---|---|
| `Window` | `init()` | GLFW, OS window, GL context |
| `Input` | `attach(window)` | GLFW callbacks (nothing to free) |
| `Shader` | `load(vs, fs)` | GL program |
| `Renderer` | `init(lightMarker)` | its two shaders |
| `Overlay` | `init(window, iniPath)` | ImGui context + backends |
| `AssetCache` | `loadMesh` / `loadTexture`, on demand | GL buffers, VAOs, textures |

### 3.2 Ownership of GPU resources

An OpenGL object is a number (`GLuint`) that refers to memory inside the driver. Like a
raw pointer, it has to be freed explicitly. **Every GL object has exactly one owner, and
that owner's destructor frees it.**

| Resource | Owner | Users hold |
|---|---|---|
| Shader program | the `Shader` object itself | — (used directly) |
| Mesh (VAO, VBO, EBO) | `AssetCache` | `const Mesh*` |
| Texture | `AssetCache` | `const Texture*` |
| ImGui GL objects | `Overlay` (via the ImGui backend) | — |
| GL context | `Window` | — |

`Mesh` and `Texture` are **handles**: plain structs holding IDs. Copying one copies the
numbers, not the GPU data, the same way copying a pointer doesn't copy what it points to.
Many `Object`s can share one mesh, so a single central owner (`AssetCache`) decides when
it dies.

`Shader` is an **owner** (RAII): its destructor calls `glDeleteProgram`. That's why it
can't be copied. Two copies would delete the same program twice.

`AssetCache` stores meshes and textures in `std::unordered_map`. Unlike `std::vector`,
an unordered_map never moves its elements when it grows, so the `const Mesh*` pointers
handed out stay valid for the cache's whole lifetime.

### 3.3 Non-copyable classes

`Window`, `Input`, `Shader`, `AssetCache` and `Overlay` all declare:

```cpp
X(const X&) = delete;
X& operator=(const X&) = delete;
```

Each of them is the single owner of something: an OS window, a pointer registered with
GLFW, a GL program, GPU memory or an ImGui context. Deleting the copy operations turns an
accidental copy into a compile error instead of a double-free at runtime.

### 3.4 "What was pressed" vs "what it means"

`Input` only reports state: "W is held", "C was pressed this frame", "the mouse moved
(12, −3)". It never decides what that does.

`Sandbox::handleInput()` translates state into meaning: "W means fly forward", "C means
toggle UI mode". The camera receives meaning, not keys: `camera.move({0, 0, 1}, dt)`.

So:
- you can rebind keys by editing one function
- the camera could be driven by a replay file or a policy instead of a keyboard
- arrow keys for pushing the agent (roadmap Milestone 2) slot in next to the WASD lines

---

## 4. Module reference

### 4.1 `Window` (`engine/core/window`)

**Responsibility:** the OS window, the OpenGL context and frame timing.

| Function | What it does |
|---|---|
| `init()` | `glfwInit`, requests an OpenGL **3.3 core** context, creates the window, makes the context current, enables vsync, loads GL function pointers with glad, prints the GL version and GPU. |
| `beginFrame()` | `glfwPollEvents()`, measures `dt` since the last frame, sets `glViewport` to the current framebuffer size. |
| `endFrame()` | `glfwSwapBuffers`: shows the frame that was just drawn. |
| `deltaTime()` | seconds since the previous frame |
| `aspect()` | framebuffer width / height (1 when minimized) |
| `toggleFullscreen()` | remembers the windowed position and size, switches to the primary monitor's video mode and back |
| `setCursorCaptured(bool)` | `GLFW_CURSOR_DISABLED` (hidden, locked, unlimited movement) or `GLFW_CURSOR_NORMAL` |
| `shouldClose()` / `close()` | read or set GLFW's close flag |
| `handle()` | the raw `GLFWwindow*`, for `Input` and ImGui only |

**How it works:**
- **The OpenGL context** is all of OpenGL's state, tied to one window and one thread.
  Before `glfwMakeContextCurrent`, `gl*` calls have nowhere to go.
- **glad.** Windows only exports OpenGL 1.1. Every newer function has to be looked up in
  the driver at runtime, and `gladLoadGLLoader` does that once a context is current.
- **Double buffering.** You draw into a hidden back buffer, and `glfwSwapBuffers` flips it
  to the screen, so a half-drawn frame is never visible. With `glfwSwapInterval(1)`
  (vsync), the swap waits for the monitor's refresh, which caps the frame rate at the
  refresh rate and prevents tearing.
- **Events.** The OS queues messages ("key down", "window moved"). `glfwPollEvents`
  processes the queue and runs callbacks. A program that stops polling is marked
  "Not responding".
- **Timing.** `glfwGetTime()` returns a `double`. The subtraction is done in `double` and
  only the small result is converted to `float`, so precision doesn't degrade as the
  program runs longer.
- **The viewport is set every frame** from `glfwGetFramebufferSize`. That handles
  resizing, fullscreen and high-DPI screens (where a 1600×900 window can be 3200×1800
  pixels) without a resize callback. The window is resizable.

### 4.2 `Input` (`engine/core/input`)

**Responsibility:** the state of the keyboard and mouse *this frame*.

| Function | Meaning |
|---|---|
| `attach(window)` | registers the scroll callback, enables sticky keys |
| `update()` | snapshot this frame's state; call once per frame after `window.beginFrame()` |
| `held(key)` | key is down this frame |
| `pressed(key)` | down this frame, up last frame (true for exactly one frame) |
| `released(key)` | up this frame, down last frame |
| `mouseDelta()` | cursor movement since last frame, in pixels (+y = down) |
| `scroll()` | wheel steps this frame (+1 = away from you) |
| `resetMouse()` | report zero movement next frame instead of a jump |

Keys use GLFW's constants (`GLFW_KEY_W`, …), which `input.h` makes available.

**How it works:**

- **Edge detection.** `update()` copies `now` into `prev`, then reads every key with
  `glfwGetKey`:

  ```
  frame:      1     2     3     4
  key down?   no    YES   YES   no
  held        -     ✓     ✓     -
  pressed     -     ✓     -     -
  released    -     -     -     ✓
  ```

  Use `held` for continuous actions (movement) and `pressed` for toggles. Otherwise a
  toggle flips 60 times a second.
- **Polling vs callbacks.** Keys and the mouse position have a "current state", so they're
  *polled*. Scroll doesn't, so it arrives through a *callback* during `glfwPollEvents()`.
  The callback adds to `scrollPending`, and `update()` moves that total into
  `scrollAmount` and resets it.
- **Reaching `this` from a C callback.** GLFW callbacks are plain functions with no object.
  `attach()` stores `this` in the window's *user pointer* slot, and the static
  `scrollCallback` reads it back with `glfwGetWindowUserPointer`. **Nothing else may use
  the user pointer**, and `Input` must never be copied or moved after `attach()`.
- **Sticky keys.** `GLFW_STICKY_KEYS` makes a tap shorter than one frame still read as
  pressed once, so it can't be missed.
- **Mouse jumps.** When the cursor switches between captured and free, its reported
  position jumps. `resetMouse()` makes the next `update()` start from the new position, so
  that jump doesn't spin the camera. `Sandbox::setUiMode` calls it on every switch.
- The loop starts at `GLFW_KEY_SPACE` (32). Lower codes aren't valid keys, and querying
  them makes GLFW report errors.

### 4.3 `Camera` (`engine/graphics/camera`)

**Responsibility:** where the viewer is, where they look, and how 3D maps to the screen.

| Member | Meaning |
|---|---|
| `look(mouseDelta)` | yaw += dx·sensitivity, pitch −= dy·sensitivity, pitch clamped to ±89° |
| `zoom(scroll)` | fov −= scroll·zoomStep, clamped to [`MIN_FOV`, `MAX_FOV`] |
| `move(localDir, dt)` | moves along camera-relative axes: x = right, y = up, z = forward |
| `view()` | `glm::lookAt(position, position + front, up)` |
| `projection(aspect)` | `glm::perspective(fov, aspect, 0.1, 100)` |
| `position`, `fov`, `speed`, `sensitivity`, `zoomStep` | public, so the UI can edit them |
| `yaw`, `pitch`, `front`, `right`, `up` | private, kept consistent by `updateVectors()` |

**How it works** (maths in [ENGINE.md](ENGINE.md) §4–5):
- **Yaw and pitch → direction.** They are spherical coordinates. `cos` and `sin` give
  `front`. `right = front × worldUp`, and `up = right × front`. Yaw −90° means looking
  down −Z, and the camera starts at (0, 2, 6) tilted 15° down, looking at the origin.
- **Why ±89°.** At exactly 90°, `front` is parallel to world-up. Their cross product is
  the zero vector, normalizing it gives NaN, and the camera breaks.
- **`move` converts camera space to world space** with `right·x + worldUp·y + front·z`.
  Vertical movement (E/Q) uses *world* up, so it's always straight up even when you're
  looking at the floor.
- The direction is **normalized** first, so W+D isn't √2 ≈ 1.41× faster than W alone.
- Distance = `speed × dt`, so speed in units per second is the same at any frame rate.
- The camera knows nothing about keys or GLFW. It receives meanings (turn this much, move
  this way).

### 4.4 `Shader` (`engine/graphics/shader`)

**Responsibility:** one GPU program (a vertex stage and a fragment stage).

| Function | What it does |
|---|---|
| `load(vsPath, fsPath)` | read both files → compile each stage → link → on success replace the old program; on failure print the driver's log and return `false` |
| `use()` | `glUseProgram` |
| `setBool/Int/Float/Vec3/Mat4(name, value)` | upload a uniform to the *currently used* program |

**How it works:**
- **Compile, then link.** Each stage is compiled separately (`compileStage`). Linking
  joins them and checks that the vertex stage's `out` variables match the fragment
  stage's `in` variables. After linking, the stage objects are deleted, because the
  program keeps its own copy.
- **Errors.** File, compile and link errors print the exact file and the driver's message,
  then `load` returns `false`, and `Renderer::init` and `Sandbox::init` stop the program.
  You never render with a broken program.
- **Reloading.** `load` can be called again. The new program replaces the old one only if
  it links, which is the basis for live shader editing later.
- **Uniform cache.** `glGetUniformLocation` is a string lookup inside the driver, so each
  answer is cached per name. The cache is `mutable` because filling it doesn't change the
  shader's observable state, which lets the setters stay `const`.
- **A location of −1** means the name isn't in the program, either a typo or a uniform the
  compiler removed because it's unused. `glUniform*` silently ignores −1, so a misspelled
  uniform gives no error, just a missing effect.
- Setters affect the program bound with `use()`. Always call `use()` first.

### 4.5 `Mesh` (`engine/graphics/mesh`)

**Responsibility:** geometry in GPU memory.

| Type / function | Meaning |
|---|---|
| `Vertex` | `position` (vec3), `normal` (vec3), `uv` (vec2): 32 bytes |
| `MeshData` | CPU-side: `vector<Vertex>`, `vector<unsigned>` indices, bounds |
| `Mesh` | GPU-side handle: `VAO`, `VBO`, `EBO`, `indexCount`, bounds |
| `Mesh::valid()` | has a VAO and at least one index |
| `Mesh::size()` | `boundsMax − boundsMin`, the model-space extents |
| `uploadMesh(data)` | creates the VAO/VBO/EBO and returns the handle |
| `destroyMesh(mesh)` | deletes the GL objects and zeroes the handle |

**How it works:**
- **VBO:** the vertex bytes in GPU memory.
- **EBO:** indices, 3 per triangle, so vertices shared by several triangles are stored once.
- **VAO:** not data but a *recipe*: "attribute 0 is 3 floats at offset 0, stride 32
  bytes; attribute 1 is 3 floats at offset 12; attribute 2 is 2 floats at offset 24; use
  this EBO". `glBindVertexArray(VAO)` before a draw call restores all of that at once.
- Offsets come from `offsetof(Vertex, field)`, so they can't drift from the struct.
- The EBO binding is stored *inside* the VAO, so it's bound while the VAO is bound, and
  the VAO is unbound first. Unbinding the EBO while the VAO is bound would erase it from
  the recipe.
- **The vertex layout is a contract** with the shaders: `layout (location = 0/1/2)` in
  `lit.vs` must match the attribute numbers here.

### 4.6 `Texture` (`engine/graphics/texture`)

**Responsibility:** an image in GPU memory.

| Type / function | Meaning |
|---|---|
| `Texture` | handle: `id`, `width`, `height`, `valid()` |
| `loadTextureFile(path, out)` | load with stb_image → upload → generate mipmaps |
| `destroyTexture(t)` | `glDeleteTextures` and zero the handle |

**How it works:**
- `texture.cpp` is the **only file** with `#define STB_IMAGE_IMPLEMENTATION`. stb_image is
  header-only, and the define makes exactly one `.cpp` contain its function bodies. A
  second definition would cause duplicate-symbol link errors.
- Images are flipped on load, because image files store the top row first while OpenGL
  texture coordinates start at the bottom.
- 1, 3 and 4 channels map to `GL_RED`, `GL_RGB` and `GL_RGBA`. `GL_UNPACK_ALIGNMENT` is
  set to 1, so images whose row size isn't a multiple of 4 bytes upload correctly.
- Filtering is trilinear (`LINEAR_MIPMAP_LINEAR`) with repeat wrapping.

### 4.7 OBJ loader (`engine/assets/obj_loader`)

**Responsibility:** parse a Wavefront `.obj` file into `MeshData`. No GL calls.

`bool loadOBJ(path, MeshData& out)` supports:
- `v`, `vt`, `vn` and `f` lines
- corner forms `v`, `v/vt`, `v//vn` and `v/vt/vn`
- negative (relative) indices
- polygons with any number of corners

Everything else (`mtllib`, `usemtl`, `o`, `g`, `s`, `l`, …) is ignored.

**How it works:**
- **The core problem.** OBJ indexes position, UV and normal *separately* (`6/1/1`), but
  OpenGL uses one index per vertex. Each unique `(v, vt, vn)` triplet becomes one GL
  vertex. A hash map, keyed on the triplet packed into a 64-bit integer (21 bits each),
  reuses vertices that appear again.
- **Indices** are 1-based in OBJ, and negative ones count back from the end of the list
  read so far.
- **Polygons** are triangulated as a fan around the first corner: (0,1,2), (0,2,3),
  (0,3,4)… That's correct for convex faces, and it keeps the winding order.
- **Missing normals.** A face without normals gets a flat normal from the cross product of
  two edges. Those corners are never de-duplicated, because the same position needs a
  different normal on each face.
- **Bounds** are computed over the vertices actually used, which is what `Mesh::size()`
  reports.
- Malformed faces are skipped with a warning that includes the file and line number. A
  file with no usable faces returns `false`.

### 4.8 `AssetCache` (`engine/assets/asset_cache`)

**Responsibility:** load each mesh and texture once, hand out pointers, free everything
at the end.

| Function | Meaning |
|---|---|
| `loadMesh(name, path)` | returns the cached mesh if `name` is already loaded; otherwise `loadOBJ` + `uploadMesh`; `nullptr` on failure |
| `loadTexture(name, path)` | same, for textures |
| `mesh(name)` / `texture(name)` | lookup only; `nullptr` if not loaded |
| `~AssetCache()` | `destroyMesh` / `destroyTexture` on everything |

Names are your own keys (`"cube"`), separate from file paths, so asking for the same name
twice never uploads a second copy.

### 4.9 `Scene` (`engine/scene/scene`)

**Responsibility:** *what* is in the world and *where*. Pure data, no GL.

| Type | Fields |
|---|---|
| `Transform` | `position`, `rotation` (Euler, **degrees**), `scale`; `matrix()` builds the model matrix |
| `Material` | `color`, `texture` (`const Texture*`, may be null), `useTexture` |
| `Light` | `position`, `color`, `ambient`, `specular`, `visible` (shows the marker) |
| `Object` | `name`, `mesh` (`const Mesh*`), `transform`, `material`, `visible` |
| `Scene` | `vector<Object> objects`, one `Light`; `spawn(...)` returns the new object's **index**; `find(name)` |

**How it works:**
- `Transform::matrix()` is `T · Rx · Ry · Rz · S`. Matrices apply right to left, so a
  vertex is scaled first, then rotated around Z, Y and X, then moved into place
  ([ENGINE.md](ENGINE.md) §1.7).
- `scene.h` only forward-declares `Mesh` and `Texture`, because it stores pointers. So the
  scene layer doesn't pull in OpenGL headers.
- `spawn` returns an **index**, not a pointer. `objects` is a `std::vector`, and adding
  an object can move all the others in memory, which would invalidate pointers. Indices
  stay valid. That's how the planned simulation will find the bean and the box each frame.

### 4.10 `Renderer` (`engine/graphics/renderer`)

**Responsibility:** turn a `Scene` seen from a `Camera` into pixels.

| Member | Meaning |
|---|---|
| `init(lightMarker)` | load `lit` and `unlit` shaders, enable depth testing, remember which mesh draws the light |
| `draw(scene, camera, aspect)` | one complete frame of 3D drawing |
| `settings` | `RenderSettings`: `background` colour, `polygonMode` (fill / wireframe / points) |

**`draw()` step by step:**

1. Set the polygon mode, clear colour and depth.
2. Compute `view` and `projection` once.
3. **`drawObjects`:** `lit` shader. Per-frame uniforms are set once (camera, light,
   texture unit 0). Then for each visible object with a valid mesh: set `model`,
   `objectColor` and `useTexture`, bind the texture if used, bind the VAO, and call
   `glDrawElements`.
4. **`drawLightMarker`:** `unlit` shader, the marker mesh at the light's position scaled
   to 0.1, in the light's colour.
5. Unbind the VAO and restore fill mode, so later drawing (ImGui) starts from a clean state.

**The shaders** (`content/shaders/`):

| File | Inputs | Uniforms | Output |
|---|---|---|---|
| `lit.vs` | location 0 position, 1 normal, 2 uv | `model`, `view`, `projection` | world position, world normal, uv |
| `lit.fs` | the above | `objectColor`, `lightColor`, `lightPos`, `viewPos`, `ambientStrength`, `specularStrength`, `useTexture`, `diffuseTexture` | Phong-lit colour |
| `unlit.vs` | location 0 position | `model`, `view`, `projection` | clip position |
| `unlit.fs` | — | `color` | flat colour |

The lighting is **Phong** ([ENGINE.md](ENGINE.md) §6):
`(ambient + diffuse + specular) × lightColor × baseColor`, where
`diffuse = max(N·L, 0)`, `specular = specularStrength · max(V·R, 0)^32`, and
`baseColor = objectColor`, multiplied by the texture colour when `useTexture` is on.
Normals are transformed by the **normal matrix** `transpose(inverse(model))`, so they
stay perpendicular to the surface under non-uniform scale.

### 4.11 `Overlay` (`sandbox/ui/overlay`)

**Responsibility:** the ImGui debug panel. It lives in `sandbox/`, not `engine/`, because
which panels exist depends on the program.

| Function | Meaning |
|---|---|
| `init(window, iniPath)` | create the ImGui context, set up the GLFW + OpenGL3 backends; layout is saved to `build/imgui.ini` |
| `beginFrame()` / `endFrame()` | start an ImGui frame / render it on top of the scene |
| `setMouseEnabled(bool)` | toggles `ImGuiConfigFlags_NoMouse`, so ImGui ignores the mouse while you fly |
| `wantsTextInput()` | true while an ImGui text field has focus (for example Ctrl+click on a slider), so hotkeys don't fire while typing |
| `drawScenePanel(scene, settings, camera)` | the panel: FPS, Render, Light, Objects, Camera sections |

**How it works:**
- ImGui is **immediate mode**. There are no widget objects. Every frame you call
  `ImGui::DragFloat3("position", &value)`, which draws the widget and, if the user dragged
  it, writes the new value straight into your variable. That's why the panel takes
  references to `Scene`, `RenderSettings` and `Camera`: it edits them directly.
- `io.IniFilename` stores a `const char*`, so `iniPath` is kept as a member that lives as
  long as the overlay.
- The ImGui OpenGL3 backend has its own small GL loader, so it doesn't need glad.

### 4.12 `Sandbox` (`sandbox/sandbox`)

**Responsibility:** this specific program. It owns every subsystem, decides what goes in
the scene and what each key means, and runs the frame loop.

| Function | Role |
|---|---|
| `init()` | startup in the order from §2.2 |
| `loadScene()` | load cube/bean/plane and the texture, spawn the three objects, give every object the texture (off by default) |
| `run()` | the frame loop |
| `handleInput()` | Esc quits. F11 and C (when not typing in ImGui) toggle fullscreen and UI mode. In fly mode: mouse looks, scroll zooms, WASD/QE moves. |
| `update(dt)` | advances the world. Empty for now; the physics goes here. |
| `draw()` | renderer, then overlay |
| `setUiMode(on)` | frees or captures the cursor, resets the mouse delta, enables or disables ImGui's mouse |

**Controls:**

| Key | Action |
|---|---|
| Mouse | look (fly mode) |
| W A S D | forward / left / back / right |
| E / Q | up / down (world vertical) |
| Scroll | zoom (field of view) |
| C | toggle between fly mode and UI mode (cursor free, ImGui usable) |
| F11 | fullscreen |
| Esc | quit |

---

## 5. One frame, following the data

```
OS events ──glfwPollEvents──► GLFW key table, scroll callback
                                   │
                         input.update()
                                   │  held/pressed, mouseDelta, scroll
                                   ▼
                       Sandbox::handleInput()
                                   │  look(Δ), zoom(s), move(dir, dt)
                                   ▼
                              Camera ── position, front, fov
                                   │
          Scene (objects, light) ──┤
                                   ▼
                        renderer.draw(scene, camera, aspect)
                                   │  view, projection, per-object model + material
                                   ▼
                    GPU: lit.vs → rasterizer → lit.fs → back buffer
                                   │
                    overlay: ImGui reads/writes Scene, RenderSettings, Camera
                                   │
                         window.endFrame() ── swap ──► screen
```

Data only flows one way inside a frame. Input produces state, Sandbox turns it into
changes, the scene and camera hold the result, and the renderer reads them. The only
thing that writes back into the scene is the ImGui panel, which happens after the 3D draw
and so takes effect in the next frame.

---

## 6. Conventions

| Topic | Convention |
|---|---|
| Axes | right-handed, **Y up**. The floor is the XZ plane at y = 0. The default camera looks down −Z. |
| Units | 1 unit = 1 metre (the cube is 1×1×1 at scale 0.5). Seconds for time. |
| Angles | **degrees** in `Transform`, `Camera::yaw/pitch` and `fov`. Converted with `glm::radians` exactly where GLM needs radians. |
| Colours | `glm::vec3` in 0–1. `Sandbox` uses `rgb(r, g, b)` to write them as 0–255. |
| Vertex attributes | location 0 = position, 1 = normal, 2 = uv (the `Vertex` struct ↔ the shaders) |
| Files | `snake_case.h/.cpp`, one class per pair, named after the class |
| Names | `PascalCase` types, `camelCase` functions and members, `UPPER_CASE` constants |
| Includes | always from `src/`: `"engine/graphics/mesh.h"`. Third-party includes use `<>`. |
| Errors | print `[Subsystem] message` to `std::cerr` and return `false` / `nullptr`; `Sandbox::init` stops on failure |
| Comments | none in source; explanations live in this document |

---

## 7. How to extend it

**Add a model.** Put the `.obj` file in `content/models/`, then in `Sandbox::loadScene()`:

```cpp
const Mesh* donut = assets.loadMesh("donut", "content/models/donut.obj");
scene.spawn("Donut", donut, {-1.5f, 0.5f, 0.0f}, glm::vec3(0.5f), rgb(220, 80, 120));
```

**Move an object every frame.** Keep the index from `spawn` as a member of `Sandbox`, then
change the object in `update()`:

```cpp
int beanIndex = -1;                                   // Sandbox member
beanIndex = scene.spawn("Bean", bean, ...);           // in loadScene()
scene.objects[beanIndex].transform.rotation.y += 90.0f * dt;   // in update()
```

**Add a texture.** `assets.loadTexture("name", "content/textures/file.png")`, then set
`obj.material.texture`. Turn it on with `useTexture` in code or the UI checkbox.

**Add a shader uniform.** Declare it in the `.fs`/`.vs` file, then set it in
`Renderer::drawObjects` with the matching setter. If nothing changes, check the name: a
typo gives location −1, which is silently ignored (§4.4).

**Add a UI control.** Add an `ImGui::` call in the matching `Overlay::draw*Section`, or
add a new section function and call it from `drawScenePanel`.

**Add a hotkey.** Add an `input.pressed(GLFW_KEY_...)` check in `Sandbox::handleInput()`.
Use `held` for continuous actions.

**Add an engine class.** Create `src/engine/<area>/name.h/.cpp`. CMake picks it up on the
next build. Keep it free of `sandbox/` and ImGui includes.

**Plug in the physics** (roadmap Milestone 1). The simulation goes in `src/sim/` (no GL).
`Sandbox` gets a `World world;` member, and `update()` becomes a fixed-timestep loop that
then copies the results into the scene:

```cpp
accumulator += std::min(dt, 0.25f);
while (accumulator >= SIM_DT) {
    world.step(action, SIM_DT);
    accumulator -= SIM_DT;
}
scene.objects[beanIndex].transform.position = {world.agent.pos.x, 0.5f, world.agent.pos.y};
```

The `sim` target in CMake is created automatically once `src/sim/` contains a `.cpp`.

---

## 8. Known limitations

- **No fixed timestep yet.** `update(dt)` uses the variable frame time. Fine for camera
  movement; the physics will need the fixed-step loop above.
- **One light**, Phong shading, no shadows.
- **Euler rotations** in `Transform` (X, then Y, then Z axes) can gimbal-lock. That's fine
  for placing objects by hand.
- **No `glGetError` checking.** GL errors are silent. For debugging, a GL 4.3+ debug
  context with `glDebugMessageCallback` is the modern option.
- **glad was generated for GL 4.6** while the context is 3.3, so calling a 4.x function
  compiles but crashes at runtime (its pointer is null).
- **The texture multiplies the object colour.** Set the colour to white to see the
  texture's own colours.
- **`imgui.ini` lives in `build/`**, so deleting the build folder resets the panel layout.
