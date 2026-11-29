-- Falls, bounces a few times, then removes itself.

gravity = -14.0
bounciness = 0.45
lifetime = 6.0

velocity = 0.0

function OnUpdate(self, dt)
    local t = self.transform
    local floor = t.scale.y * 0.5

    velocity = velocity + gravity * dt
    t.position.y = t.position.y + velocity * dt
    if t.position.y < floor then
        t.position.y = floor
        velocity = -velocity * bounciness
    end

    t.rotation.y = t.rotation.y + dt * 1.5

    lifetime = lifetime - dt
    if lifetime <= 0 then
        self:destroy()
    end
end
