# The C++ in This Codebase

This document explains the **C++ choices** in `src/`: why one place takes a value and another
a reference, why some classes have destructors and others don't, why `Object` holds a raw
pointer, and so on. For *what* each class does, see [ARCHITECTURE.md](ARCHITECTURE.md).

Every section follows the same pattern: **the rule**, **where it's used** and **what would go
wrong otherwise**. Section 12 is a cheat sheet.

---

## 1. Values, references and pointers

These are three ways to hand something to a function or store it in a struct, and each one
says something different.

| Form | Says | Can be null? | Can be re-pointed? | Copies? |
|---|---|---|---|---|
| `T x` (value) | "I get my own copy" | no | — | yes |
| `const T& x` | "I only read yours" | no | no | no |
| `T& x` | "I will change yours" | no | no | no |
| `T* x` / `const T* x` | "I use yours; it might not exist; I don't own it" | **yes** | yes | no |

### 1.1 Pass small things by value

```cpp
void Camera::look(glm::vec2 mouseDelta);
void Camera::move(glm::vec3 localDir, float dt);
int  Scene::spawn(..., glm::vec3 position, glm::vec3 scale, glm::vec3 color);
```

`glm::vec2` is 8 bytes and `glm::vec3` is 12, about the size of a pointer. Copying them is
as cheap as passing a reference, and the function gets its own copy to modify freely.
`Camera::move` relies on that:

```cpp
void Camera::move(glm::vec3 localDir, float dt) {
    ...
    localDir = glm::normalize(localDir);   // changes the local copy, not the caller's vector
```

With a `const glm::vec3&` this line wouldn't compile, and with a `glm::vec3&` it would
secretly change the caller's variable.

**Rule of thumb:** built-in types (`int`, `float`, `bool`) and small GLM vectors go by value.

### 1.2 Pass big things you only read by `const&`

```cpp
void Shader::setMat4(const std::string& name, const glm::mat4& value) const;
void Renderer::draw(const Scene& scene, const Camera& camera, float aspect) const;
bool loadOBJ(const std::string& path, MeshData& out);
```

- A `glm::mat4` is 64 bytes.
- A `std::string` copy may allocate memory.
- A `Scene` holds a whole `std::vector<Object>`. Passing it by value would copy every
  object, every frame.

`const&` passes the address and promises not to modify. The renderer only *reads* the scene,
so the signature itself documents that drawing never changes the world.

### 1.3 Pass by non-const `&` when the function is supposed to change it

```cpp
void Overlay::drawScenePanel(Scene& scene, RenderSettings& settings, Camera& camera);
```

The ImGui panel exists to edit these objects. `ImGui::DragFloat3("position", &value)` writes
straight into them. A non-const reference makes "this function modifies your object" visible
at the call site's type.

References also mean **"this must exist"**. `Input::attach(Window& window)` can't be called
with "no window". Compare that with a pointer parameter, where every function would have to
check for null.

### 1.4 Output parameters: `bool` result + `T& out`

```cpp
bool loadOBJ(const std::string& path, MeshData& out);
bool loadTextureFile(const std::string& path, Texture& out);
bool readFile(const std::string& path, std::string& out);   // shader.cpp
```

These functions can fail, and they produce something big when they succeed. The `bool`
answers "did it work?" and the reference receives the result. The caller owns the storage:

```cpp
MeshData data;
if (!loadOBJ(path, data))
    return nullptr;
```

The modern alternative is `std::optional<MeshData> loadOBJ(path)`, which returns either a
value or "nothing". Both are fine. The out-parameter form was kept because it's explicit and
reads naturally next to the GL-style code around it.

### 1.5 Raw pointers mean "I use it, I don't own it, it may be absent"

```cpp
struct Object   { const Mesh* mesh = nullptr; ... };
struct Material { const Texture* texture = nullptr; ... };
const Mesh* AssetCache::loadMesh(...);   // nullptr = failed
Object*     Scene::find(const std::string& name);   // nullptr = not found
```

Why a pointer and not a reference here?

1. **It can be absent.** A material without a texture has `texture == nullptr`. A reference
   can't be empty.
2. **It can be changed later.** `obj.material.texture = defaultTexture;` re-points it. A
   reference is bound once, at creation, forever.
3. **It can live in a struct that gets copied and assigned.** A struct with a reference
   member can't be assigned (`a = b` won't compile), which would break
   `other.material = obj.material` in the overlay and `std::vector<Object>`.

**Raw pointers in this codebase never own anything.** Nobody ever calls `delete` on them.
The owner is always someone else (`AssetCache`, §2.4). Whoever holds the pointer has to make
sure the owner outlives it, and §5 explains why that holds here.

`const Mesh*` is a **pointer to const**: through it you can read the mesh but not change it.
Objects can *use* a mesh, but only `AssetCache` may modify or free one. (The other
spelling, `Mesh* const`, means "a pointer that can't be re-pointed", which isn't what's
wanted here.)

### 1.6 Handles from C libraries

```cpp
GLFWwindow* window = nullptr;   // Window
GLFWwindow* window = nullptr;   // Input
```

GLFW is a C library, so it hands out raw pointers to its own objects. `Window` owns its
pointer and frees it with `glfwDestroyWindow`. `Input` just borrows it. OpenGL does the same
thing with numbers instead of pointers (`GLuint id`). Those are handles too, freed with
`glDelete*`.

### 1.7 Why `spawn` returns an index, not a pointer

```cpp
int Scene::spawn(...);   // returns objects.size() - 1
```

`objects` is a `std::vector`. When it grows past its capacity, it allocates a bigger block
and **moves every element**, so every pointer to an `Object` dangles. An index (`2`) stays
valid. The planned simulation will refer to the bean and box by index for this reason
(§6.2 has more on containers).

### 1.8 Smart pointers: why there are none

- **`std::unique_ptr<T>`** means "I own this heap object, and it's freed when I die". An
  earlier design used it for `Renderer` and `Overlay`, so they could be created late inside
  `init()`. Once those classes got their own two-phase `init()` (§2.6), they could be plain
  members. A plain member is simpler than a heap allocation plus a pointer, so the
  `unique_ptr`s went away.
- **`std::shared_ptr<T>`** means "several owners; freed when the last one lets go". Nothing
  here has unclear ownership. Every resource has exactly one owner, so shared ownership
  would only hide who is responsible.

Use `unique_ptr` when you need a heap object with one owner: a polymorphic object, something
created conditionally, or something whose size isn't known at compile time.

---

## 2. Object lifetime: constructors and destructors

### 2.1 RAII: the destructor frees what the object acquired

RAII ("Resource Acquisition Is Initialization") means that **an object that acquires a
resource releases it in its destructor**. C++ guarantees the destructor runs when the object
goes out of scope, including on early returns. So cleanup can't be forgotten.

| Class | Acquires | Destructor releases |
|---|---|---|
| `Window` | GLFW, an OS window + GL context | `glfwDestroyWindow`, `glfwTerminate` |
| `Shader` | a GL program | `glDeleteProgram` |
| `AssetCache` | every mesh and texture | `destroyMesh` / `destroyTexture` on each |
| `Overlay` | the ImGui context + backends | the three ImGui shutdown calls |

### 2.2 Destructors that only undo what actually happened

```cpp
Window::~Window() {
    if (window)
        glfwDestroyWindow(window);
    if (glfwStarted)
        glfwTerminate();
}

Overlay::~Overlay() {
    if (!initialized)
        return;
    ...
}
```

If `init()` fails halfway (say the window was created but glad failed), the destructor
still runs at the end of `main`. The guards make it undo only the steps that succeeded.
Without them, `Overlay::~Overlay` would call `ImGui::DestroyContext()` on a context that was
never created, and crash on the way out.

### 2.3 Classes *without* destructors (the rule of zero)

`Camera`, `Scene`, `Input`, `Renderer` and `Sandbox` declare no destructor. They own no
resource *directly*. Their members clean up after themselves:

- `Scene`'s `std::vector` frees its memory.
- `Renderer`'s two `Shader` members free their programs.
- `Sandbox`'s members free everything, in reverse order (§2.5).

This is the **rule of zero**: if every member manages itself, the class needs no
destructor, copy or move code of its own. Most classes should look like this.

### 2.4 Handles without destructors: `Mesh` and `Texture`

`Mesh` and `Texture` hold GL IDs but deliberately have **no** destructor:

```cpp
struct Mesh { GLuint VAO = 0; GLuint VBO = 0; GLuint EBO = 0; ... };
void destroyMesh(Mesh& mesh);
```

If `Mesh` freed its buffers in a destructor, then every *copy* of a `Mesh` would free them
too:
- `meshes[name] = uploadMesh(data)` creates a temporary.
- Returning by value creates copies.

The first copy to die would delete the GPU buffers that the others still use. Making it
safe would need move-only semantics (§4.3) throughout. Instead, `Mesh` is a plain
**handle**: copying it copies three numbers, like copying a pointer. **One owner,
`AssetCache`, calls `destroyMesh` exactly once per mesh.** `destroyMesh` then resets the
handle to `Mesh{}`, so a stale copy reads as "invalid" (`VAO == 0`) instead of pointing at
deleted IDs.

Both models are valid, and the codebase uses each where it fits:
- **owner types** (`Shader`): one user, self-cleaning, non-copyable
- **handle types** (`Mesh`, `Texture`): shared by many, cleaned by a central owner

### 2.5 Member order is construction and destruction order

```cpp
class Sandbox {
    Window     window;     // constructed 1st, destroyed LAST
    Input      input;
    Camera     camera;
    AssetCache assets;
    Scene      scene;
    Renderer   renderer;
    Overlay    overlay;    // constructed last, destroyed FIRST
    bool       uiMode = false;
};
```

C++ always constructs members in **declaration order** and destroys them in **reverse**,
whatever order you write them in the initializer list. So the order of these lines *is*
the shutdown sequence:
1. ImGui shuts down.
2. Shaders are deleted.
3. Meshes and textures are deleted.
4. Finally the window and GL context go.

Put `assets` above `window`, and its destructor would call `glDeleteBuffers` after the
context is gone.

Also note that `Sandbox` has no destructor of its own. The member order *is* its cleanup
code (rule of zero, §2.3).

### 2.6 Two-phase initialization: constructor + `init()`

```cpp
Sandbox::Sandbox() : window(WINDOW_WIDTH, WINDOW_HEIGHT, "Sandbox") {}   // can't fail
bool Sandbox::init() { if (!window.init()) return false; ... }         // can fail
```

Two C++ facts force this split:

1. **A constructor can't return a value.** To report failure, it would have to throw an
   exception (§9).
2. **Members are constructed before the owner's constructor body runs.** `Sandbox`'s
   members, including `Renderer` and its `Shader`s, all exist before any line of
   `Sandbox::init()` executes, so before the GL context exists. Their constructors therefore
   **must not call OpenGL**.

That's why `Shader() = default;` does nothing and `Shader::load()` does the work, and why
`Renderer::init()` and `Overlay::init()` exist.

### 2.7 Member initializer lists

```cpp
Window::Window(int width, int height, std::string title)
    : width(width), height(height), title(std::move(title)) {}
```

The part after `:` initializes members **directly**, instead of default-constructing them
and assigning in the body. It's required in two cases:

- **Members without a default constructor.** `Window` has none, because it needs a size and
  a title. So `Sandbox` *must* initialize it in its list: `: window(WINDOW_WIDTH, ...)`.
- **Const and reference members** (none here).

Notice `width(width)`. Inside the parentheses, `width` is the **parameter**, which hides
the member with the same name, and outside them is the member being initialized. That's
legal and common, but some codebases prefix members (`m_width`) to avoid the ambiguity.

### 2.8 Default member initializers

```cpp
GLFWwindow* window = nullptr;
float fov = 75.0f;
glm::vec3 position{0.0f, 2.0f, 6.0f};
std::array<bool, GLFW_KEY_LAST + 1> now{};
```

These are the values a member gets when no constructor says otherwise. They guarantee that
nothing is ever uninitialized. An uninitialized `GLFWwindow*` would hold a random address,
and `if (window)` in the destructor would then "free" garbage.

`{}` on the `std::array` zero-fills all of it, so every key starts as "not pressed".

### 2.9 `= default` and `= delete`

```cpp
Shader() = default;                           // "generate the normal constructor"
Shader(const Shader&) = delete;               // "copying is forbidden"
Shader& operator=(const Shader&) = delete;
```

- **`= default`**: once a class declares other constructors or special members, writing
  `= default` restores the compiler-generated default constructor and documents that it's
  intentionally trivial.
- **`= delete` on copying**: see §4.

---

## 3. `const` and `constexpr`

### 3.1 `const` member functions

```cpp
float     Window::aspect() const;
glm::mat4 Camera::view() const;
void      Renderer::draw(const Scene&, const Camera&, float) const;
void      Shader::setMat4(...) const;
```

A trailing `const` promises that the function doesn't modify the object. That has a
practical effect: **only `const` functions can be called on a `const` object or through a
`const&`**. `Renderer::drawObjects` receives `const Camera& camera` and calls
`camera.view()`, which compiles only because `view()` is `const`.

Mark every function that only reads as `const`. Otherwise `const` refuses to spread through
your code.

### 3.2 `mutable`: a cache inside a `const` object

```cpp
mutable std::unordered_map<std::string, GLint> uniformCache;   // Shader
```

`Shader::setMat4` is `const`: setting a uniform doesn't change the C++ `Shader` object. But
it fills the location cache the first time a name is used. `mutable` allows that one member
to change inside `const` functions. It's meant for exactly this kind of hidden bookkeeping
(caches, counters, mutexes) that doesn't change the object's observable state.

### 3.3 `const` locals

```cpp
const glm::mat4 view = camera.view();
const Material& mat = obj.material;
```

They state that a value won't change after this line, so the reader can stop tracking it,
and the compiler catches an accidental write.

### 3.4 `constexpr` vs `const` for constants

```cpp
static constexpr float MIN_FOV = 1.0f;          // Camera
constexpr int WINDOW_WIDTH = 1600;              // sandbox.cpp
constexpr float LIGHT_MARKER_SCALE = 0.1f;      // renderer.cpp
const glm::vec3 WORLD_UP(0.0f, 1.0f, 0.0f);     // camera.cpp
const GLenum POLYGON_MODES[] = {GL_FILL, GL_LINE, GL_POINT};
```

- `constexpr` = **known at compile time**. It can be used where the language needs a
  compile-time value, like array sizes and template arguments. Use it for plain numbers.
- `const` = **can't change after initialization**, but the value may be computed when the
  program starts. `WORLD_UP` is `const` because GLM's `vec3` constructor isn't guaranteed to
  be usable at compile time.
- `static constexpr` inside a class means one shared constant for the class (not one per
  object), accessed as `Camera::MIN_FOV`. The overlay uses it for the FOV slider limits.

---

## 4. Copying and moving

### 4.1 Why some classes forbid copying

```cpp
Window(const Window&) = delete;
Window& operator=(const Window&) = delete;
```

`Window`, `Input`, `Shader`, `AssetCache` and `Overlay` each own something unique. Imagine
copying a `Shader`:

```cpp
Shader a; a.load(...);   // a.id = 3
Shader b = a;            // b.id = 3 too (default copy copies the number)
// end of scope: ~b deletes program 3, then ~a deletes program 3 AGAIN
```

That's a **double free**. Deleting the copy operations turns it into a compile error at the
line that tries to copy. `Input` is non-copyable for a different reason: GLFW holds a
pointer to one specific `Input` object (`glfwSetWindowUserPointer(window, this)`), so a copy
would be an object GLFW doesn't know about.

This is the **rule of three**: if a class needs a custom destructor, it almost certainly
needs to decide what copying means too. Here, the decision is "copying is not allowed".

### 4.2 Deleting copy also disables moving

Declaring the copy operations (even as deleted) stops the compiler from generating **move**
operations. So these classes can't be moved either. That's fine, because they live as
members of `Sandbox`, which itself is never copied or moved. If you ever need, say, a
`std::vector<Shader>`, give `Shader` a move constructor that steals the `id` and sets the
source's `id` to 0. That's the **rule of five**.

### 4.3 `std::move`: handing over instead of copying

```cpp
Window::Window(int width, int height, std::string title)
    : ..., title(std::move(title)) {}

bool Overlay::init(Window& window, std::string path) {
    iniPath = std::move(path);
```

This is the **sink parameter** pattern. A function that keeps its own copy of a string
takes it **by value**, then `std::move`s that copy into the member:

- Called with a temporary (`"Sandbox"`): the string is built once, then *moved*. Moving
  steals the internal buffer, so nothing is copied.
- Called with a variable: one copy into the parameter, then a cheap move.

`std::move` doesn't move anything by itself. It's a cast that says "I'm done with this
object, you may take its contents". After the move, `path` is valid but unspecified
(typically empty), so it's not used again.

One place in the code could use this and doesn't: `Scene::spawn` ends with
`objects.push_back(obj)`, which copies `obj`, including its `name` string. Using
`objects.push_back(std::move(obj))` would move it instead. At three objects it doesn't
matter.

### 4.4 Return by value is cheap

```cpp
glm::mat4 Transform::matrix() const;
Mesh uploadMesh(const MeshData& data);
glm::mat4 Camera::view() const;
```

Returning a local object by value doesn't copy it. Compilers construct it directly in the
caller's variable (**return value optimization**, RVO), and C++17 guarantees this for
returned temporaries. So "return the result" is the default way to produce a value, and out
parameters (§1.4) are only for when you also need a success flag.

---

## 5. Lifetimes: why every pointer here is safe

A non-owning pointer is safe as long as **what it points to outlives the pointer**. Here's
how long everything lives:

| Thing | Lives in | Lifetime |
|---|---|---|
| every subsystem | `Sandbox` members | from `Sandbox sandbox;` to the end of `main` |
| `Mesh`, `Texture` | `AssetCache`'s maps | the whole program (never removed) |
| `Object` | `scene.objects` | the whole program (never removed) |
| `const Mesh*` in `Object` | `scene.objects` | destroyed **before** `assets` (§2.5), so never dangling |
| `GLFWwindow*` in `Input` | `Input` | `window` outlives `input` (declared earlier) |
| `iniPath` | `Overlay` member | as long as ImGui (which stores `iniPath.c_str()`) |

Two subtler cases:

- **`unordered_map` keeps pointers valid; `vector` doesn't.** `AssetCache` hands out
  `&meshes[name]`. `std::unordered_map` stores each element in its own heap node, and
  rehashing only relinks nodes without moving them, so those pointers survive later inserts.
  In a `std::vector`, the same pointers would dangle the moment it reallocated.
- **`c_str()` points into the string.** ImGui stores the `const char*` from
  `io.IniFilename = iniPath.c_str()` and reads it again on shutdown. If `iniPath` were a
  local variable in `init()`, ImGui would read freed memory. That's why it's a member.

---

## 6. Containers

### 6.1 `std::array` vs `std::vector`

```cpp
std::array<bool, GLFW_KEY_LAST + 1> now{};   // Input
std::vector<Object> objects;                 // Scene
```

- **`std::array<T, N>`**: fixed size known at compile time, stored *inside* the object (no
  heap). The number of keys never changes, so it fits. It's also a value type, so
  `prev = now;` copies the whole array in one line.
- **`std::vector<T>`**: grows at runtime, stored on the heap, elements contiguous. Right for
  "any number of objects".

### 6.2 `std::vector`: contiguous, but elements can move

`std::vector` is the default container: fast to iterate, cache-friendly, and what
`glBufferData` wants (`data.vertices.data()` is a pointer to contiguous `Vertex`es, ready to
upload). The cost is that growing can **relocate every element** (§1.7, §5).

### 6.3 `std::unordered_map`: lookup by key

| Where | Key → value | Why a map |
|---|---|---|
| `AssetCache` | `"cube"` → `Mesh` | load-once by name, stable pointers |
| `Shader::uniformCache` | `"model"` → location | avoid repeated driver lookups |
| OBJ loader | packed `(v, vt, vn)` → vertex index | de-duplicate vertices |

Average O(1) lookup. Unlike `std::map`, it isn't sorted, which isn't needed here.

Note the expression in `AssetCache::loadMesh`:

```cpp
return &(meshes[name] = uploadMesh(data));
```

`meshes[name]` inserts a default `Mesh` if the key is new and returns a **reference** to the
stored element. Assigning to it returns that same reference, and `&` takes its address. So
in one line: store the mesh, then return a pointer to the copy that lives in the map.

---

## 7. Language features used along the way

### 7.1 Range-based `for`, and `&` vs `const&` in the loop

```cpp
for (const Object& obj : scene.objects)   // read only      (Renderer)
for (Object& obj : scene.objects)         // modify each    (Sandbox::loadScene)
for (Object& other : scene.objects)       // modify each    (Overlay, apply material)
```

Without `&`, each iteration would **copy** the element, and changes would go to the copy.
`for (Object obj : ...)` followed by `obj.material.texture = x` would silently do nothing.

### 7.2 Structured bindings

```cpp
for (auto& [name, m] : meshes)
    destroyMesh(m);
```

A map's elements are `std::pair<const std::string, Mesh>`. `auto& [name, m]` unpacks the
pair into two named references, which reads better than `pair.first` / `pair.second`. The `&`
matters: `destroyMesh` resets the mesh in place.

### 7.3 `if` with a declaration

```cpp
if (const Mesh* existing = mesh(name))
    return existing;
```

The variable is declared *and* tested in the condition (a non-null pointer counts as true),
and it only exists inside the `if`. That's a compact "look it up; if found, use it".

### 7.4 `auto`

```cpp
auto it = meshes.find(name);                                      // the iterator type is long
auto* self = static_cast<Input*>(glfwGetWindowUserPointer(window)); // the type is already on the right
```

Use `auto` when the type is obvious from the right-hand side or is noise. Explicit types are
used everywhere else, so you can read the code without an IDE.

### 7.5 Anonymous namespaces

```cpp
namespace {
bool readFile(...);              // shader.cpp
GLuint compileStage(...);        // shader.cpp
bool validKey(int key);          // input.cpp
const glm::vec3 WORLD_UP(...);   // camera.cpp
glm::vec3 rgb(int, int, int);    // sandbox.cpp
}
```

Everything in an unnamed namespace is **private to that `.cpp` file** (internal linkage).
Helpers don't leak into other files, and two files can each have their own `readFile`
without a duplicate-symbol link error. It's the C++ replacement for marking free functions
`static`.

### 7.6 A `static` member function as a C callback

```cpp
class Input {
    static void scrollCallback(GLFWwindow* window, double xOffset, double yOffset);
};
glfwSetScrollCallback(window, scrollCallback);
```

GLFW wants a plain C function pointer. A normal member function can't be one, because it
needs a hidden `this` argument. A `static` member function has no `this`, so it converts to
a plain function pointer, yet it can still access `Input`'s private members. The missing
`this` comes back through the user pointer:

```cpp
auto* self = static_cast<Input*>(glfwGetWindowUserPointer(window));
self->scrollPending += yOffset;
```

`glfwGetWindowUserPointer` returns `void*` ("a pointer to something"). `static_cast` turns
it back into the `Input*` that was stored.

### 7.7 Lambdas

```cpp
glfwSetErrorCallback([](int code, const char* message) {
    std::cerr << "[GLFW] error " << code << ": " << message << "\n";
});
```

A lambda is an unnamed function written inline. It only works as a C callback because it
captures nothing (empty `[]`). A captureless lambda converts to a plain function pointer,
but `[this]` or `[&]` would not.

### 7.8 Forward declarations

```cpp
struct GLFWwindow;               // window.h
class Window;                    // input.h
struct Mesh; struct Texture;     // scene.h
class Camera; struct Scene;      // renderer.h, overlay.h
```

A forward declaration says "this type exists" without its definition. It's enough to
declare **pointers and references** to it. The `.cpp` then includes the full header.

Benefits:
- **Faster builds.** `window.h` doesn't drag GLFW's 6000 lines into every file that
  includes it.
- **Fewer rebuilds.** Changing `camera.h` doesn't recompile files that only mention
  `Camera&`.
- **No include cycles.**

Use the same keyword (`struct` or `class`) as the real definition, because some compilers
warn about a mismatch.

### 7.9 `struct` vs `class`

In C++ they differ only in default access (`struct` = public, `class` = private). The
codebase uses them to signal intent:

- **`struct`** = plain data with no rules between fields: `Vertex`, `MeshData`, `Mesh`,
  `Texture`, `Transform`, `Material`, `Light`, `Object`, `Scene`, `RenderSettings`. Anyone
  may read or write any field.
- **`class`** = an object with **invariants**, rules that must stay true:
  - `Window`, `Input`, `Shader`, `AssetCache`, `Renderer`, `Overlay`, `Sandbox`
  - `Camera`: `front`/`right`/`up` must always match `yaw`/`pitch`. They're private, and
    only `look()` changes the angles, followed by `updateVectors()`. The settings that can't
    break anything (`fov`, `speed`, `position`) stay public for the UI.

### 7.10 `enum` with an underlying type

```cpp
enum PolygonMode : int { POLYGON_FILL = 0, POLYGON_WIREFRAME = 1, POLYGON_POINTS = 2 };
int polygonMode = POLYGON_FILL;
```

`enum class` would normally be preferred, because it's scoped and doesn't convert to `int`
implicitly. Here, though, `ImGui::Combo` needs an `int*` to write into, so the setting is
stored as a plain `int` and the unscoped enum provides readable names for its values. The
`POLYGON_` prefix avoids name clashes, since unscoped enumerators leak into the surrounding
scope.

### 7.11 Unused parameters

```cpp
void Sandbox::update([[maybe_unused]] float dt) {}
void Input::scrollCallback(GLFWwindow* window, double, double yOffset);
```

With `-Wextra`, an unused parameter is a warning. There are two ways to say "unused on
purpose":
- leave the parameter **unnamed** (`double`): for callbacks whose signature is fixed by
  GLFW and whose value you'll never need
- add **`[[maybe_unused]]`**: for parameters that will be used soon (the physics will use
  `dt`), so the name stays as documentation

### 7.12 Casts

```cpp
dt = (float)(now - lastTime);                    // numeric conversion
(GLsizei)data.indices.size()                     // size_t → GL's int type
(void*)offsetof(Vertex, normal)                  // GL API quirk: offsets passed as pointers
(const char*)glGetString(GL_VERSION)             // GLubyte* → char*
static_cast<Input*>(glfwGetWindowUserPointer(w)) // void* → Input*
```

- C-style `(T)x` casts are used for **numeric conversions** (`double`→`float`,
  `size_t`→`GLsizei`), where intent is obvious and short code reads better.
- `static_cast` is used for the **pointer conversion**, where getting it wrong is dangerous
  and the explicit name documents what kind of conversion it is.
- Be aware: a C-style cast silently picks the most permissive conversion that works. The
  `(const char*)glGetString(...)` line is really a `reinterpret_cast` (it reinterprets bytes
  as chars). That's fine there, but it's why `static_cast` is the safer default when you're
  unsure.

### 7.13 Bit manipulation and fixed-width integers

```cpp
uint64_t cornerKey(const Corner& c) {
    return ((uint64_t)(c.v + 1) << 42) | ((uint64_t)(c.vt + 1) << 21) | (uint64_t)(c.vn + 1);
}
```

Three indices are packed into one 64-bit number, 21 bits each, so it can be a hash-map key
without writing a custom hash for a struct. `uint64_t` guarantees exactly 64 bits on every
platform, where plain `long` is 32 bits on Windows and 64 on Linux. The `+ 1` maps "missing"
(−1) to 0, so it fits in an unsigned field.

### 7.14 `offsetof` and `sizeof`: C++ layout meets the GPU

```cpp
glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
```

The GPU reads raw bytes, so it has to be told where each field sits inside a `Vertex`.
`sizeof(Vertex)` (32) is the stride between vertices, and `offsetof(Vertex, normal)` (12) is
where the normal starts. Computing these from the struct, instead of hand-writing `12` and
`32`, means adding or reordering a field can't silently break the layout.

---

## 8. Headers and source files

- **`#pragma once`** at the top of every header makes it included at most once per `.cpp`,
  even if several headers include it. Without it, the struct definitions would appear twice
  and fail to compile.
- **Headers declare, `.cpp` files define.** Function bodies go in `.cpp` files, so changing
  an implementation recompiles one file, not everything that includes the header.
- **Tiny functions are defined in the header** (`deltaTime()`, `valid()`, `size()`,
  `mouseDelta()`). A function defined inside a class body is implicitly `inline`, so it's
  allowed in a header and the compiler can inline it at no cost.
- **Header includes are minimal.** `shader.h` includes only what its declarations need
  (`glad`, `glm`, `<string>`, `<unordered_map>`). `<fstream>` and `<iostream>` are in
  `shader.cpp`, because every file that includes a header pays its compile cost.
- **One definition rule.** Something defined in a header that isn't `inline` (like the
  stb_image function bodies) must be compiled in exactly one `.cpp`. That's why
  `STB_IMAGE_IMPLEMENTATION` is defined in `texture.cpp` only.

---

## 9. Error handling: return values, not exceptions

```cpp
bool Window::init();                    // false = failed, already printed why
const Mesh* AssetCache::loadMesh(...);  // nullptr = failed
```

Failures are reported by **return value**, and the caller decides what to do. Usually that
means `Sandbox::init` returns `false` and `main` exits with code 1.

Why not exceptions?
- The failures here are expected and handled one level up (a missing file, a shader typo).
- Much of the code talks to C APIs (GLFW, OpenGL) that don't throw anyway.
- Combined with RAII (§2), an early `return false` is already safe: destructors clean up
  whatever was created.

The one place exceptions appear is a **local** `try`/`catch` in the OBJ loader, because
`std::stoi` throws on bad input:

```cpp
try {
    raw[field] = std::stoi(part);
} catch (...) {
    return false;
}
```

The exception is caught right where it happens and turned back into a return value, so it
never escapes into the rest of the program.

---

## 10. Things deliberately *not* used

| Feature | Why not (here) |
|---|---|
| Global variables | destroyed after `main` returns, when the GL context is already gone (§2.5); hidden coupling |
| `static` local variables | hidden state that survives between calls (the old `static bool f11Pressed`); replaced by `Input`'s `prev` array |
| `new` / `delete` | every object is either a member or in a container; nothing needs manual heap management |
| `shared_ptr` | no shared ownership exists; every resource has one owner (§1.8) |
| Inheritance / `virtual` | no family of interchangeable types yet. It would appear if, say, several renderers or environments had to be swapped at runtime. |
| Templates (own) | nothing needs to be generic over types yet |
| Exceptions across functions | see §9 |

---

## 11. Common mistakes these choices prevent

| Mistake | What prevents it |
|---|---|
| copying a `Shader` and deleting its program twice | `= delete` copy operations (§4.1) |
| freeing GPU memory after the context is destroyed | member order in `Sandbox` (§2.5), no globals |
| a pointer to an `Object` dangling after another `spawn` | `spawn` returns an index (§1.7) |
| a pointer to a mesh dangling after another `loadMesh` | `unordered_map` node stability (§5) |
| ImGui reading a freed ini path | `iniPath` stored as a member (§5) |
| destructor crashing after a half-finished `init()` | guarded destructors (§2.2) |
| GL calls before the context exists | constructors make no GL calls; two-phase init (§2.6) |
| a loop that "modifies" copies | `for (Object& obj : ...)` with `&` (§7.1) |
| hand-counted vertex offsets drifting from the struct | `offsetof` / `sizeof` (§7.14) |

---

## 12. Cheat sheet

**Passing a parameter:**

```
Is it small (int, float, bool, glm::vec2/3/4)?          → by value          T x
Does the function only read it?                         → const reference   const T& x
Does the function change the caller's object?           → reference         T& x
Might it not exist, or will it be stored/re-pointed?    → pointer           T* / const T*
Will the function keep its own copy (e.g. a string)?    → by value + std::move into the member
```

**Storing a member that refers to something else:**

```
I own it and it's a normal object         → plain member       Shader litShader;
I own it but must create it later/on heap → std::unique_ptr<T>
Someone else owns it, may be absent       → raw pointer        const Mesh* mesh;
Element of a vector that may grow         → index              int beanIndex;
```

**Writing a class that holds a resource (window, GL object, C library handle):**

```
1. Constructor: store settings only; no GL, nothing that can fail.
2. init()/load(): acquire; return bool.
3. Destructor: release only what was acquired (guard with if).
4. Delete the copy constructor and copy assignment.
5. Declare it as a member AFTER whatever it depends on (e.g. after Window).
```

**Writing a plain data type:** use a `struct` with default member initializers, and no
destructor, copy or move code (rule of zero).
