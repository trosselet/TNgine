-- Press E to drop a crate. Each crate runs its own copy of falling.lua.

spawn_height = 7.0
spawned = 0

function OnUpdate(self, dt)
    if Input.key_down(Key.E) then
        local position = Vec3(math.random() * 8 - 4, spawn_height, math.random() * 8 - 4)
        local crate = Scene.spawn("cube", "Crate", position)
        crate.transform.scale = Vec3(0.45)
        crate:set_color(0.3 + math.random() * 0.7, 0.3 + math.random() * 0.7, 0.3 + math.random() * 0.7)
        crate:set_script("Scripts://falling.lua")
        spawned = spawned + 1
    end
end
