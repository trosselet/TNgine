-- Floats up and down around its starting height.

amplitude = 0.5
frequency = 2.0
base_y = nil    -- captured on the first update

function OnUpdate(self, dt)
    local position = self.transform.position
    if base_y == nil then
        base_y = position.y
    end
    position.y = base_y + math.sin(Time.elapsed() * frequency) * amplitude
end
