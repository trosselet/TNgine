#version 450
#include "frame.glsl"

// The boxes of the creatures (App/VoxelRenderer.h, PartData): one instance each, no vertex buffer.
struct Part { vec4 center, x, y, z, color; };
layout(set = 0, binding = 2, std430) readonly buffer PartBlock { Part parts[]; } bodies[];

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec3 outLight;
layout(location = 2) out vec4 outFog;
layout(location = 3) out vec3 outView;
layout(location = 4) out vec3 outShine;
layout(location = 5) flat out vec3 outTint;

void main()
{
    const vec2 corners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(1, 1), vec2(-1, 1), vec2(-1, -1));
    Part part = bodies[pc.pass].parts[gl_InstanceIndex];
    int face = gl_VertexIndex / 6;
    vec2 corner = corners[gl_VertexIndex % 6];
    float way = (face & 1) == 0 ? 1.0 : -1.0;
    vec3 x = part.x.xyz, y = part.y.xyz, z = part.z.xyz, axis;
    vec3 position = part.center.xyz;
    vec2 size;
    if (face < 2)      { axis = x; position += x * way + z * corner.x - y * corner.y; size = vec2(length(z), length(y)); }
    else if (face < 4) { axis = y; position += y * way + x * corner.x + z * corner.y; size = vec2(length(x), length(z)); }
    else               { axis = z; position += z * way + x * corner.x - y * corner.y; size = vec2(length(x), length(y)); }
    vec3 normal = normalize(axis) * way;

    // As the blocks around (voxel.vert).
    float sky = part.x.w, lamp = part.y.w, glow = part.z.w;
    sky = sky * sky * (0.35 + 0.65 * sky);
    vec3 light = frame.skyLight.rgb * sky * (0.80 + 0.20 * normal.y - 0.07 * abs(normal.x));
    light += frame.sunLight.rgb * max(dot(normal, frame.sunDirection.xyz), 0.0) * smoothstep(0.55, 1.0, sky);
    light += vec3(1.35, 0.82, 0.46) * lamp * lamp + vec3(0.010, 0.011, 0.018) + vec3(0.62, 0.34, 0.30) * (0.80 + 0.20 * normal.y) * frame.horizon.w;
    outLight = mix(light, vec3(1.15), glow);
    outShine = vec3(0.0);
    outTint = part.color.rgb * part.color.rgb;

    // The tile keeps its grain: a small box shows a small piece of it.
    vec2 uv = clamp((corner * min(size * (part.color.w > 0.0 ? part.color.w : 1.6), vec2(0.49))) + 0.5, 0.01, 0.99);
    uint tile = uint(part.center.w);
    outUV = (vec2(tile % 16u, tile / 16u) + uv) / 16.0;

    float distance = length(position.xz) * 0.8 + length(position) * 0.2;
    float amount = clamp((distance - frame.sunLight.w) / (frame.skyLight.w - frame.sunLight.w), 0.0, 1.0);
    outFog = vec4(SkyColor(normalize(vec3(position.x, max(position.y, 0.0) * 0.3, position.z))), amount * amount * (3.0 - 2.0 * amount));
    outView = position;
    gl_Position = frame.viewProjection * vec4(position, 1.0);
}
