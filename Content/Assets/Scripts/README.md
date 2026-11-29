# Lua scripting API

Attach a script to an entity:

```cpp
entity.AddComponent<ScriptComponent>("Scripts://my_script.lua");
```

## Script lifecycle

| Function | Called |
|----------|--------|
| `OnCreate(self)` | once, when the script starts on the entity |
| `OnUpdate(self, dt)` | every frame (`dt` in seconds) |
| `OnDestroy(self)` | when the entity is destroyed or the script removed |
| `OnReload(self)` | after a hot reload (instead of `OnCreate`) |

Every entity runs its own copy of the file: top-level variables (`speed = 2.0`) belong to that entity.

**Hot reload.** Save the file while the game runs and it is reloaded on every entity using it.
- A variable your script changed at runtime (a velocity, a counter) keeps its live value.
- A variable still at its initial value takes the new value from the file, so tweaking a constant applies immediately.
- An error is logged with file and line, and only that script pauses until you fix it.

## API

### `Entity` (`self`)

| Member | Description |
|--------|-------------|
| `self.name` | read / write |
| `self.transform` | `Transform`, or `nil` once destroyed |
| `self:world_position()` | `Vec3`, world space (includes parents) |
| `self.parent` / `self:set_parent(e)` / `self:children()` | hierarchy (`set_parent(nil)` detaches) |
| `self:set_color(r, g, b [, a])` / `self:get_color()` | mesh colour (sRGB, 0..1) |
| `self:set_script("Scripts://x.lua")` | attach / replace a script |
| `self:destroy()` | removed at the end of the frame (with its children) |
| `self:valid()` | `false` once destroyed |

### `Transform`

`position`, `rotation` (Euler angles in radians), `scale`: `Vec3` fields that can be modified in place (`t.position.y = 2`) or replaced (`t.position = Vec3(0, 1, 0)`).
`forward()`, `right()`, `up()`: local axes (forward is -Z).

### `Vec3`

`Vec3(x, y, z)`, `Vec3(v)`, `Vec3()`. Fields `x y z`; operators `+ - * /` and unary `-`. Methods:
`length()`, `length_squared()`, `normalized()`, `dot(b)`, `cross(b)`, `distance(b)`, `lerp(b, t)`, `copy()`, `set(x, y, z)`.

### `Scene`

| Function | Description |
|----------|-------------|
| `Scene.find(name)` | first entity with that name, or `nil` |
| `Scene.create(name [, parent])` | empty entity |
| `Scene.spawn(mesh, name [, position])` | entity with a mesh: `"cube"`, `"sphere"`, `"plane"` |
| `Scene.count()` | number of entities |

### `Input` and `Key`

| Function | Description |
|----------|-------------|
| `Input.key_held(Key.W)` / `key_down` / `key_released` | held / pressed this frame / released this frame |
| `Input.mouse_held(button)` / `mouse_down(button)` | 0 = left, 1 = right, 2 = middle |
| `Input.mouse_position()` / `Input.mouse_delta()` | two numbers (x, y) |
| `Input.scroll()` | wheel delta this frame |

Keyboard input reads as released while a UI text field has focus, and mouse buttons and scroll while the cursor is over a UI.
`Key` contains `A`..`Z`, `D0`..`D9`, `F1`..`F12`, `Space`, `Escape`, `Enter`, `Tab`, `Backspace`, `Left`, `Right`, `Up`, `Down`, `LeftShift`, `LeftControl`, `LeftAlt`.

### `Time`, `Log`, `math`

| Function | Description |
|----------|-------------|
| `Time.delta()` | frame time in seconds |
| `Time.elapsed()` | scene time in seconds |
| `Log.info(...)` / `Log.warn(...)` / `Log.error(...)` | engine log (`print` too) |
| `math.clamp(v, lo, hi)` / `math.lerp(a, b, t)` / `math.sign(v)` | in addition to Lua's standard `math` |
