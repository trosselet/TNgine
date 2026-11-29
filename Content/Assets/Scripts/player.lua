-- WASD / arrow keys to move, Space to jump.

speed = 4.0
jump_speed = 6.5
gravity = -18.0
ground_y = 0.5

velocity_y = 0.0

function OnCreate(self)
    Log.info("Player ready:", self.name)
end

function OnUpdate(self, dt)
    local t = self.transform

    local move = Vec3(0, 0, 0)
    if Input.key_held(Key.W) or Input.key_held(Key.Up)    then move.z = move.z - 1 end
    if Input.key_held(Key.S) or Input.key_held(Key.Down)  then move.z = move.z + 1 end
    if Input.key_held(Key.A) or Input.key_held(Key.Left)  then move.x = move.x - 1 end
    if Input.key_held(Key.D) or Input.key_held(Key.Right) then move.x = move.x + 1 end

    if move:length() > 0 then
        move = move:normalized()
        t.position = t.position + move * (speed * dt)
        -- Face the direction of travel (forward is -Z).
        t.rotation.y = math.atan(-move.x, -move.z)
    end

    local grounded = t.position.y <= ground_y + 0.001
    if grounded and Input.key_down(Key.Space) then
        velocity_y = jump_speed
    end

    velocity_y = velocity_y + gravity * dt
    t.position.y = t.position.y + velocity_y * dt
    if t.position.y < ground_y then
        t.position.y = ground_y
        velocity_y = 0
    end
end
