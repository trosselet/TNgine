-- Orbit camera: hold the right mouse button to rotate, scroll to zoom.

target = Vec3(0, 1, 0)
distance = 10.0
yaw = 0.55
pitch = 0.42
sensitivity = 0.005
auto_rotate = 0.0     -- radians per second when idle

function OnUpdate(self, dt)
    if Input.mouse_held(1) then
        local dx, dy = Input.mouse_delta()
        yaw = yaw - dx * sensitivity
        pitch = math.clamp(pitch + dy * sensitivity, -1.2, 1.45)
    else
        yaw = yaw + auto_rotate * dt
    end

    distance = math.clamp(distance - Input.scroll() * 0.8, 2.0, 40.0)

    local offset = Vec3(math.sin(yaw) * math.cos(pitch), math.sin(pitch), math.cos(yaw) * math.cos(pitch))
    local t = self.transform
    t.position = target + offset * distance
    -- Looking back at the target: pitch around X, then yaw around Y.
    t.rotation = Vec3(-pitch, yaw, 0)
end
