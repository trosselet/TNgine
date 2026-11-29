-- Spins the entity around its Y axis.
-- Try it: change `speed` while the Sandbox runs and save. The new value applies live.

speed = 0.8

function OnUpdate(self, dt)
    local rotation = self.transform.rotation
    rotation.y = rotation.y + speed * dt
end
