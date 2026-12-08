# Push-the-Box RL: Roadmap

**Goal:** write your own RL algorithm in PyTorch and train it to drive the bean so that it
pushes the cube onto a goal spot. Use this engine to watch it learn.

**How to read this:**

- **Section B** is the path. Milestones 1–7 go in order, and **Milestone 7 is the finish
  line**. Each milestone ends with a **Done when** check. Don't start the next one until it passes.
- **Section C** explains collision in detail. You need it in Milestone 2.
- **Section D** is the RL theory, tied to this task. Read it alongside Milestones 5–7.

---

## A. Where you are now

**Done:**

- CMake build (MSYS2 UCRT64 + Ninja)
- `Mesh` struct plus an OBJ loader that handles quads, `v/vt/vn` de-duplication, missing
  normals and bounds ([obj_loader.cpp](../../src/obj_loader.cpp))
- the bean, cube and floor plane all loaded from files
- a single frame timer in `Window::refresh()` ([window.cpp:132](../../src/window.cpp#L132))

**Missing.** Everything below is about these:

- Nothing moves on its own. There's no simulation and no fixed timestep.
- There's no environment API, no Python side and no replays.

**Your models' sizes,** which become the physics sizes:

| Object | Model bounds | Scale in `main.cpp` | Size in the world | Physics shape |
|---|---|---|---|---|
| bean  | x,z ±0.99, y −1…3 | 0.5 | ≈0.5 radius, 2 tall | **circle, r = 0.5** |
| cube  | ±1                | 0.5 | 1 × 1 × 1           | **square, half-extent 0.5** |
| plane | ±1 (flat)         | 10  | 20 × 20             | **walls at ±10** |

The bean and the cube both already sit on the floor at y = 0.5, so a physics position
`(x, y)` maps to the render position `(x, 0.5, y)`.

**Tip:** shrink the arena to ±5 (plane scale 5) for training. A smaller arena means the
agent bumps into the box more often while it's still exploring randomly.

---

## B. The path

```
 sim/   pure C++, no OpenGL:  World · step() · Env reset()/step()
   │
   ├── linked into main.exe (viewer)  → push by hand, play replays
   ├── linked into sim_test.exe       → headless speed + determinism tests
   └── built as pushbox.dll (C API)   → Python (ctypes + NumPy) → PyTorch training
                                                     │ writes
                              runs/<run>/  metrics.csv · checkpoints · replays/*.csv
                                                     │ read by
                                                main.exe (viewer)
```

Two rules keep this clean:

1. `sim/` never includes glad, GLFW or ImGui. GLM is fine, because it's header-only maths.
2. The viewer only *reads* sim state and copies it into `Object` transforms. It knows
   nothing about rewards or policies.

Training and viewing never run at the same time. Training writes files, and the viewer
reads them.

---

### Milestone 1: A world that moves (fixed timestep)

**What you learn:** separating simulation from rendering, and fixed-timestep integration.

- [ ] Create `sim/world.h` and `sim/world.cpp`, containing:
  - a `Body` with `pos` and `vel` (`glm::vec2`) and `invMass`
  - a `World` containing the agent, the box, the goal and `arenaHalf`, plus a
    `void step(glm::vec2 action, float dt)`
- [ ] In CMake, add `add_library(sim STATIC sim/world.cpp)` and link `main` against it.
- [ ] Add a fixed timestep to the main loop. Read Glenn Fiedler's **"Fix Your Timestep!"** first.
      The core of it:

  ```cpp
  const double SIM_DT = 1.0 / 60.0;
  double accumulator = 0.0;
  // every frame:
  accumulator += std::min((double)window.deltaTime, 0.25);  // cap so a stall can't snowball
  while (accumulator >= SIM_DT) { world.step(action, SIM_DT); accumulator -= SIM_DT; }
  ```

  The physics always moves in steps of exactly 1/60 s. The frame rate only decides *how
  many* of those steps run each frame.
- [ ] After stepping, copy the sim state into the scene: the bean's position is
      `(agent.pos.x, 0.5, agent.pos.y)`, and the same for the cube. Keep the index that
      `spawnObject` used for each, so you can find them again.
- [ ] Add floor friction as velocity damping: `vel *= std::exp(-damping * dt)`. Using
      `exp` keeps it correct whatever `dt` is.

**Done when:** a box launched with an initial velocity slides and comes to rest at the same
spot with vsync on and with vsync off.

---

### Milestone 2: Push it by hand (collision)

**What you learn:** 2D collision detection and response. All of it is in **Section C**.

- [ ] Map the arrow keys (WASD already flies the camera) to an action vector and pass it to
      `world.step`.
- [ ] Implement circle-vs-box collision and the arena walls (Section C).
- [ ] Add a goal marker: the cube mesh, flattened to `(goalR, 0.02, goalR)`.
- [ ] Detect success: `length(box.pos - goal) < goalR` turns the marker green.
- [ ] Add an ImGui "Sim" panel with live sliders for masses, damping, acceleration and max
      speed, plus a **Reset** button.
- [ ] Add a top-down camera preset. Judging contact from above is far easier.

**Done when:** you can push the box onto the goal by hand without fighting the controls. If
it's awkward for you, it will be awkward for the agent, so tune the physics now.

---

### Milestone 3: The environment, headless

**What you learn:** what an RL environment *is*, which is the contract between the world
and the learner.

- [ ] Write `sim/env.h` with an `Env` class that wraps a `World`:
  - `reset(seed) → obs`
  - `step(action) → obs, reward, terminated, truncated`
- [ ] Fix the spec below and write it down. Python will depend on the exact order of the
      observation values.

  | | v1 spec |
  |---|---|
  | **Observation** (8 floats) | box − agent (2), goal − box (2), agent velocity (2), box velocity (2). Divide positions by `arenaHalf` and velocities by `maxSpeed`. |
  | **Action** | Discrete(9): 8 directions + no-op. Each maps to a unit vector × acceleration. |
  | **Control rate** | physics at 60 Hz with **action repeat 4**, so the agent decides 15 times a second |
  | **Terminated** | the box centre is within `goalR` (0.5) of the goal |
  | **Truncated** | after 300 decisions (20 s) |
  | **Reward** | +10 on success, −0.01 per decision, plus shaping γΦ(s′) − Φ(s) with Φ = −‖box − goal‖ − 0.5·‖agent − box‖ (see D) |
  | **Spawn (easy)** | agent (−2, 0), box (0, 0), goal (3, 0): everything in a line |

- [ ] Put all randomness in `reset(seed)`, using a `std::mt19937` stored in the env.
      `step` must be fully deterministic.
- [ ] Write `sim_test.exe`, a console program that:
  - runs a random policy for 1M steps and prints steps/sec, success rate and mean return
  - runs the same seed and the same action sequence twice, and checks that the final
    states are **bit-identical**

**Done when:** `sim_test` passes the determinism check and runs at least a few hundred
thousand steps per second in a Release build.

---

### Milestone 4: Python bridge (ctypes, no toolchain change)

**Why ctypes rather than pybind11:** PyTorch on Windows only runs on python.org CPython,
which is built with MSVC. A pybind11 module compiled by MinGW g++ passes C++ objects across
the boundary, and the C++ ABIs of the two compilers don't match. A **plain C interface**
avoids this: `extern "C"` functions that only take ints and pointers to float arrays. Both
compilers agree on that ABI, so your MinGW-built DLL loads through `ctypes` and you can
**stay on MSYS2**.

- [ ] Write `sim/c_api.cpp`, which steps **N environments at once** (a "VecEnv"). One call
      per batch instead of one per environment hides Python's per-call overhead.

  ```c
  void* pb_create(int n_envs);
  void  pb_reset(void* h, uint64_t seed, float* obs);           // obs: n_envs × 8
  void  pb_step (void* h, const int* actions, float* obs, float* rewards,
                 uint8_t* terminated, uint8_t* truncated, float* final_obs);
  void  pb_get_state(void* h, int env, float* state);           // for replays
  void  pb_destroy(void* h);
  ```

  When an episode ends, `pb_step` resets that environment automatically, so `obs` already
  holds the *new* episode's first observation. That's why there's also `final_obs`: for
  truncated episodes you need the last observation of the old episode to bootstrap the
  return (Section D).
- [ ] In CMake, add `add_library(pushbox SHARED ...)` with `target_link_options(pushbox PRIVATE -static)`.
      Python 3.8+ doesn't search `PATH` for a DLL's dependencies, so static linking means
      the DLL doesn't need `libstdc++-6.dll` and friends next to it.
- [ ] Set up Python. Use a **python.org** Python in a venv, not MSYS2's Python, then install
      the CPU build of `torch` plus `numpy`, `gymnasium` and `stable-baselines3`.
- [ ] Write `python/pushbox/env.py`:
  - load the DLL with `ctypes.CDLL`
  - pre-allocate the NumPy arrays once
  - pass them with `arr.ctypes.data_as(...)`
- [ ] Add a single-environment `gymnasium.Env` wrapper and run
      `gymnasium.utils.env_checker.check_env` on it.

**Done when:** a random policy run from Python gets the same success rate and steps/sec in
the same ballpark as `sim_test`.

---

### Milestone 5: Watch a working agent (SB3 baseline + replays)

**Why use someone else's PPO first:** it proves the *environment and reward* are learnable
before you debug your own algorithm. If SB3 learns and your PPO later doesn't, the bug is in
your PPO. If SB3 can't learn either, fix the environment.

- [ ] Train SB3 PPO on the easy spawn.
- [ ] Write a **replay writer**: one CSV per episode with the columns
      `step, agent_x, agent_y, box_x, box_y, goal_x, goal_y, action, reward`. Store the
      **state**, not just the actions, so the viewer never has to run physics.
- [ ] Add a **replay mode** to the viewer:
  - list `runs/` with `std::filesystem`
  - pick a CSV and load it
  - play, pause, scrub and change speed
  - set the object positions from the current row

**Done when:** SB3 reaches ≥ 80% success on the easy spawn, and you've watched it do so in
your own viewer.

---

### Milestone 6: Your own algorithm, built up to PPO

**What you learn:** policy gradients, step by step. Each step is a small change to the
previous one, and each is tested on an easy task before you move on.

1. [ ] **REINFORCE** on "walk to the goal" (no box: reward = getting close to the goal).
2. [ ] Add a learned **value baseline** (this makes it actor-critic).
3. [ ] Add **GAE** advantages.
4. [ ] Upgrade to **PPO**: clipped ratio, minibatch epochs and an entropy bonus.
5. [ ] Switch to the box task with the easy spawn.

Log everything to `runs/<name>/`:

- `metrics.csv` with return, success rate, episode length, entropy, approximate KL, clip
  fraction and explained variance
- a checkpoint every K iterations
- 3 replays per checkpoint, using **fixed evaluation seeds** so checkpoints are comparable

**Done when:** your PPO matches SB3 on the easy box task in roughly the same number of
steps, across 3 seeds.

---

### Milestone 7: Curriculum to the full task 🏁

Widen the randomization as the success rate passes about 80% at each stage:

| Stage | Agent | Box | Goal |
|---|---|---|---|
| 1 | fixed | fixed, between agent and goal | fixed |
| 2 | fixed | random offset ±1 | fixed |
| 3 | random | random | fixed |
| 4 | random | random | random |

Keep watching replays at every stage. This is where reward hacking appears, for example
hugging the box, pinning it to a wall or jiggling it to farm shaping reward.

**Done when:** your own agent pushes the box to a random goal from random starts in **≥ 90%**
of evaluation episodes. **That's the goal reached.**

---

### Milestone 8+: Optional extras

Do these once Milestone 7 passes, in any order:

- **Progress viewer:** a checkpoint slider and **ImPlot** training curves.
- **Trails** of the agent's and box's paths, drawn from a dynamic VBO (`GL_DYNAMIC_DRAW`).
- **Ghosts:** several checkpoints playing the same seed at once, semi-transparent (this
  teaches alpha blending).
- **Value heatmap** on the floor, from a `GL_R32F` texture.
- **Live mode:** a C++ MLP forward pass, plus mouse picking to drag the goal around.
- **Instanced rendering** of many environments at once.
- **Harder tasks:** box rotation (C.8), obstacles, raycast "vision", or pixel observations
  using an FBO.
- **Shadow mapping**, which makes contact much easier to judge by eye.

---

## C. Collision, explained

### C.1 Why this is a 2D problem

From above, the upright bean is a **circle** (radius r) and the upright cube is a **square**
(half-extent h). Nothing ever leaves the floor, so every collision happens in the ground
plane. You render in 3D, but the physics is 2D `(x, y)`, and the render height is fixed.
For v1 the **box doesn't rotate**, which makes the square axis-aligned and keeps the maths short.

There are only two kinds of collision:

1. **agent ↔ box:** a circle against an axis-aligned square
2. **agent or box ↔ arena wall:** a clamp

### C.2 Detection: the closest point

To test whether the circle touches the square, find the **point on the square closest to
the circle's centre**. If that point is closer than r, they overlap.

```
   ┌─────────────┐
   │             │
   │      B      ●- - - ( c )      B = box centre, h = half-extents, c = circle centre
   │             │  d               p = clamp(c, B − h, B + h)   ← closest point (●)
   └─────────────┘                  d = c − p
                                    overlap if |d| < r
                                    normal n = d / |d|      (points from box to circle)
                                    depth    = r − |d|      (how far they overlap)
```

Clamping each coordinate separately is what makes this work. Whichever side or corner of the
box the circle is near, the clamp lands on the nearest edge or corner.

**Special case:** if the circle's centre is *inside* the box, then `p = c` and `d = 0`,
which gives no direction. In that case, push out along whichever axis has the smallest
overlap. At sensible speeds this rarely happens, but it must not divide by zero.

```cpp
struct Contact { bool hit = false; glm::vec2 normal{0}; float depth = 0; };

// Normal points from the box towards the circle.
Contact circleVsBox(glm::vec2 c, float r, glm::vec2 boxPos, glm::vec2 half) {
    glm::vec2 local   = c - boxPos;                      // circle centre in box space
    glm::vec2 closest = glm::clamp(local, -half, half);  // closest point on the box
    glm::vec2 d       = local - closest;
    float dist2 = glm::dot(d, d);

    if (dist2 >= r * r) return {};                       // not touching

    if (dist2 > 1e-12f) {                                // centre outside the box
        float dist = std::sqrt(dist2);
        return { true, d / dist, r - dist };
    }
    // Centre inside the box: leave by the shallowest axis.
    glm::vec2 over = half - glm::abs(local);
    if (over.x < over.y) return { true, { local.x < 0 ? -1.f : 1.f, 0.f }, over.x + r };
    else                 return { true, { 0.f, local.y < 0 ? -1.f : 1.f }, over.y + r };
}
```

Comparing squared distances (`dist2 >= r*r`) avoids a `sqrt` in the common no-contact case.

### C.3 Response, level 1: positional push (the simplest version)

Treat the box as having no velocity of its own. Whenever the agent overlaps it, **move the
box out by the overlap depth**:

```cpp
Contact ct = circleVsBox(agent.pos, r, box.pos, half);
if (ct.hit) box.pos -= ct.normal * ct.depth;   // box moves away from the agent
```

That's the whole thing. The box moves exactly as far as the agent pushes it and stops
dead when the agent stops. Pushing off-centre makes the box slide sideways along the normal,
which is a reasonable approximation. **This is enough to train an agent.** Start here and
upgrade only if you want more realistic physics.

### C.4 Response, level 2: masses and impulses (a real push)

Now give the box a velocity and a mass, so it keeps sliding after a shove and friction slows
it down. Each contact gets two corrections.

**1. Positional correction:** separate the bodies, split by inverse mass. The heavy body
moves less. With `invMass = 1/mass`, a mass of 1 gives 1.0 and a mass of 2 gives 0.5.

**2. Velocity impulse:** remove the part of the *relative* velocity that drives them into
each other along the normal. That instant change in momentum is the **push**.

```cpp
void resolve(Body& agent, Body& box, const Contact& ct, float restitution = 0.0f) {
    float invSum = agent.invMass + box.invMass;
    if (!ct.hit || invSum == 0.0f) return;

    // 1. Separate them: total movement = depth, shared by inverse mass.
    glm::vec2 corr = ct.normal * (ct.depth / invSum);
    agent.pos += corr * agent.invMass;
    box.pos   -= corr * box.invMass;

    // 2. Cancel the approaching speed along the normal.
    float vn = glm::dot(agent.vel - box.vel, ct.normal);  // < 0 means moving towards each other
    if (vn < 0.0f) {
        float j = -(1.0f + restitution) * vn / invSum;    // impulse magnitude
        agent.vel += ct.normal * (j * agent.invMass);
        box.vel   -= ct.normal * (j * box.invMass);
    }
}
```

**Worked example.** The agent (mass 1) moves right at 2 m/s into a resting box (mass 2) on
its right.

- The normal points from the box to the agent: n = (−1, 0).
- vn = dot((2, 0), (−1, 0)) = −2, so they are approaching.
- invSum = 1 + 0.5 = 1.5, and j = 2 / 1.5 ≈ 1.33.
- The agent's velocity becomes (2, 0) + (−1, 0)·1.33 = **(0.67, 0)**.
- The box's velocity becomes (0, 0) − (−1, 0)·1.33·0.5 = **(0.67, 0)**.

They now move together at 0.67 m/s. Momentum is conserved: 1·2 = 3·0.67. With
`restitution = 0` there's no bounce, which is what pushing should feel like.

**Why the `vn < 0` check matters:** if they're already separating, an impulse would glue
them together.

### C.5 Walls

The arena is a square of half-size L. A body of radius r (or half-extent h) must stay inside
±(L − r). For each axis:

```cpp
if (b.pos.x >  L - r) { b.pos.x =  L - r; b.vel.x = std::min(b.vel.x, 0.f); }
if (b.pos.x < -L + r) { b.pos.x = -L + r; b.vel.x = std::max(b.vel.x, 0.f); }
// same for y
```

Clamp the position, and zero only the velocity component that points into the wall.

### C.6 One physics step, in order

```
step(action, dt):
  1. agent.vel += action * accel * dt
     clamp |agent.vel| to maxSpeed
  2. agent.vel *= exp(-agentDamping * dt)      floor friction
     box.vel   *= exp(-boxDamping   * dt)      (make the box's higher, so it stops quickly)
  3. agent.pos += agent.vel * dt                integrate
     box.pos   += box.vel   * dt
  4. repeat 3 times:                            fixes knock-on effects, e.g. box → wall → agent
       contact = circleVsBox(...); resolve(...)
       clamp agent and box to the walls
  5. success = |box.pos − goal| < goalR
```

Apply forces, then move, then fix overlaps. Updating velocity before position is called
**semi-implicit (symplectic) Euler**, and it's noticeably more stable than the other order.

### C.7 Pitfalls

- **Tunnelling:** if a body moves further than its own size in one step, it can jump right
  through the other body. Keep `maxSpeed * dt` well below r. For example, 4 m/s × 1/60 s ≈
  0.07, which is far less than 0.5. That's why a fixed small `dt` matters, and why you don't
  need continuous collision detection.
- **Box in a corner:** when the box is pinned against a wall, the wall clamp and the contact
  fight each other. The iterations in step 4 settle this, and a little leftover overlap is
  fine. A box stuck in a corner can't reach the goal, and the agent has to *learn* not to
  push it there. You might also end the episode early when that happens.
- **Visual size ≠ physics size:** if the bean looks like it touches the box before the
  physics agrees, your r doesn't match the mesh. Take it from the mesh bounds:
  `(boundsMax.x − boundsMin.x) / 2 × scale`.
- **Determinism:** no `rand()`, no wall-clock time and no frame-rate-dependent `dt` inside
  `step`. Same seed + same actions must give the same trajectory, or bugs can't be reproduced.

### C.8 Later: letting the box rotate

When you want it, give the box an angle θ, an angular velocity ω and a moment of inertia I.

- **Detection:** transform the circle's centre into the box's rotated frame (rotate by −θ)
  before the clamp. Transform the normal back afterwards.
- **Response:** an impulse J applied at a contact point offset r from the box's centre also
  changes ω by `(r × J) / I`. In 2D the cross product is the scalar `r.x*J.y − r.y*J.x`.
  This is what makes an off-centre push spin the box.

Erin Catto's **Box2D Lite** and his GDC talks cover this compactly.

---

## D. RL primer, using this task

**The loop:** the agent sees an observation, picks an action, the environment advances, and
the agent gets a reward. The maths framework for this is the Markov Decision Process (MDP).
"Markov" means the observation must contain everything the agent needs to decide. That's why
the v1 observation includes **velocities**: from positions alone, the agent can't tell
whether the box is still sliding.

**Policy** π(a|s) is your network. For Discrete(9) actions it outputs 9 logits, and you
sample from the resulting categorical distribution.

**Return:** G = r₀ + γr₁ + γ²r₂ + …. The **discount** γ sets a rough horizon of 1/(1−γ)
decisions. γ = 0.99 gives about 100 decisions, which is about 6.7 s at 15 Hz, and that's
enough for an easy push. Action repeat 4 is what makes it fit.

**Value** V(s) is the expected return from state s. **Advantage** A = how much better an
action did than V(s) expected.

**Policy gradient:** raise the log-probability of actions with positive advantage and lower
it for negative ones.

- With raw returns this is **REINFORCE**, which is very noisy.
- Subtracting V(s) as a baseline gives **actor-critic**, which is much less noisy.
- **GAE(λ)** blends short- and long-range advantage estimates, trading bias against variance.

**PPO:**

1. Collect a batch of experience with the current policy. PPO is **on-policy**: it only
   learns from data collected by the current policy.
2. Run several epochs of minibatch updates on that batch.
3. **Clip** the ratio π_new/π_old to [1−ε, 1+ε], so one batch can't wreck the policy.

The loss = policy term + c₁·value loss − c₂·entropy (the entropy bonus keeps it exploring).

**Typical starting settings:**

- learning rate 3e-4
- γ 0.99, λ 0.95
- clip 0.2
- a 2×64 tanh MLP
- 10 epochs per batch
- 16 parallel environments × 128 steps per batch

**Observations:**

- Use **relative** vectors (box − agent, goal − box), never raw world coordinates.
- Normalize them, and keep the order fixed.

**Reward is the hard part:**

- **Sparse reward** (+10 only on success): a random agent almost never succeeds, so there's
  nothing to learn from.
- **Potential-based shaping** γΦ(s′) − Φ(s) adds a "getting warmer" signal and provably
  doesn't change which policy is optimal (Ng et al., 1999). Use the *same* γ as PPO.
- **Expect reward hacking anyway.** That's exactly why you build the replay viewer in
  Milestone 5: a reward curve can't show you *how* the agent is cheating.

**Terminated vs truncated** is the most common PPO bug:

- **Terminated** (success): the future return really is 0, so don't bootstrap.
- **Truncated** (timeout): the episode was cut short, so bootstrap with V(final_obs).
  That's why the C API returns `final_obs`.

**What to watch while training:**

- return and success rate
- policy entropy: it should fall slowly, not collapse
- approximate KL and clip fraction: if they're large, updates are too aggressive
- the critic's explained variance

RL results vary a lot between seeds, so use **3 seeds** before concluding anything.

---

## E. Reading list

- **RL:**
  - OpenAI *Spinning Up*: concepts plus a PPO walkthrough
  - *"The 37 Implementation Details of PPO"* (ICLR blog track)
  - CleanRL's single-file `ppo.py`: compare against it **after** your own attempt
  - Sutton & Barto, chapters 3, 6 and 13
- **Physics:**
  - "Fix Your Timestep!" (Glenn Fiedler)
  - Box2D Lite and Erin Catto's GDC slides
  - Real-Time Collision Detection (Ericson), §5.2.5 on sphere vs box
- **OpenGL (for the extras):** LearnOpenGL's Instancing, Blending, Framebuffers and Shadow
  Mapping chapters.
