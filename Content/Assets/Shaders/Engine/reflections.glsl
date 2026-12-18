// Reflections of the scene in itself (screen space): a ray follows the reflection across the previous
// frame's picture, against its depth, until it goes behind something; that is what is seen there.
// What the picture does not show (off screen, hidden, behind the camera) is left to the sky.
// Read while the scene is being drawn, so every surface has its own normal and roughness.

#ifndef TNGINE_REFLECTIONS_GLSL
#define TNGINE_REFLECTIONS_GLSL

const float REFLECTION_ROUGHEST = 0.5;   // rougher: too blurred to be worth a ray
const int REFLECTION_STEPS = 28;

// Noise that differs from pixel to pixel and from frame to frame (averaged by the temporal
// anti-aliasing).
float ReflectionNoise(FrameData frame, float seed)
{
    vec2 p = gl_FragCoord.xy + 5.588238 * (frame.fogParams.w + seed);
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

// What the ray from a surface sees: its colour, and how sure it is (0: nothing found).
vec4 ScreenReflection(FrameData frame, vec3 position, vec3 normal, vec3 direction, float roughness)
{
    if (frame.reflections.x == 0u || roughness >= REFLECTION_ROUGHEST)
        return vec4(0.0);

    // A rough surface scatters: the ray goes a little aside, another way each frame.
    if (roughness > 0.08)
    {
        float turn = ReflectionNoise(frame, 17.0) * 6.2831853, spread = ReflectionNoise(frame, 31.0);
        float a = roughness * roughness;
        float lean = a * sqrt(spread / max(1.0 - spread * 0.9, 0.1)) * 0.6;
        vec3 side = normalize(cross(direction, abs(direction.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)));
        direction = normalize(direction + (side * cos(turn) + cross(direction, side) * sin(turn)) * lean);
        if (dot(direction, normal) <= 0.0)
            return vec4(0.0);
    }

    float away = distance(position, frame.cameraPosition.xyz);
    vec3 start = position + normal * (0.004 * away + 0.005);
    vec4 from = frame.previousViewProjection * vec4(start, 1.0);
    vec4 to = frame.previousViewProjection * vec4(start + direction * frame.reflectionParams.z, 1.0);
    const float NEAR = 0.05;
    if (from.w < NEAR)
        return vec4(0.0);
    if (to.w < NEAR)
        to = mix(from, to, (from.w - NEAR) / (from.w - to.w));   // towards the camera: up to it

    // Straight lines stay straight on screen, and so do depth and 1 / distance along them.
    vec4 a = vec4(from.xy / from.w * vec2(0.5, -0.5) + 0.5, from.z / from.w, 1.0 / from.w);
    vec4 b = vec4(to.xy / to.w * vec2(0.5, -0.5) + 0.5, to.z / to.w, 1.0 / to.w);
    vec4 along = b - a;
    vec2 size = vec2(textureSize(sampler2D(tngTextures[frame.reflections.y], tngSamplers[frame.reflections.z]), 0));
    if (length(along.xy * size) < 2.0)
        return vec4(0.0);   // straight at the eye
    // Only as far as the screen goes.
    vec2 edge = mix((vec2(0.0) - a.xy) / min(along.xy, -1e-6), (vec2(1.0) - a.xy) / max(along.xy, 1e-6), greaterThan(along.xy, vec2(0.0)));
    float last = clamp(min(edge.x, edge.y), 0.0, 1.0);

    float noise = ReflectionNoise(frame, 0.0);
    float before = 0.0, hit = -1.0;
    for (int i = 0; i < REFLECTION_STEPS; ++i)
    {
        float t = (float(i) + 0.2 + 0.8 * noise) / float(REFLECTION_STEPS);
        t = last * t * sqrt(t);   // closer together near the surface
        vec4 p = a + along * t;
        float depth = SampleTextureLod(frame.reflections.y, frame.reflections.z, p.xy, 0.0).r;
        if (p.z > depth)
        {
            // Behind what is seen there. Just behind (it is what the ray hits), or passing far behind it?
            float scene = frame.reflectionParams.y / (depth - frame.reflectionParams.x);
            float nearest = 1.0 / (a.w + along.w * before), furthest = 1.0 / p.w;
            if (min(nearest, furthest) < scene + 0.25 + 0.03 * scene)
            {
                hit = t;
                break;
            }
        }
        before = t;
    }
    if (hit < 0.0)
        return vec4(0.0);

    // Exactly where it goes in.
    float outside = before, inside = hit;
    for (int i = 0; i < 6; ++i)
    {
        float middle = 0.5 * (outside + inside);
        vec4 p = a + along * middle;
        if (p.z > SampleTextureLod(frame.reflections.y, frame.reflections.z, p.xy, 0.0).r)
            inside = middle;
        else
            outside = middle;
    }
    vec4 p = a + along * inside;
    float scene = frame.reflectionParams.y / (SampleTextureLod(frame.reflections.y, frame.reflections.z, p.xy, 0.0).r - frame.reflectionParams.x);
    float ray = 1.0 / p.w;
    if (ray > scene + 0.12 + 0.02 * scene)
        return vec4(0.0);   // it went behind the edge of something

    // Less and less sure towards the borders of the picture, at the end of the ray, on rough surfaces.
    vec2 border = min(p.xy, 1.0 - p.xy);
    float sure = smoothstep(0.0, 0.08, min(border.x, border.y));
    float travelled = (1.0 / p.w - from.w) / (abs(to.w - from.w) > 1e-3 ? (to.w - from.w) : 1e9);
    sure *= 1.0 - smoothstep(0.7, 1.0, travelled);
    sure *= 1.0 - smoothstep(REFLECTION_ROUGHEST * 0.5, REFLECTION_ROUGHEST, roughness);
    vec3 color = SampleTextureLod(frame.reflections.x, frame.reflections.w, p.xy, 0.0).rgb;
    return vec4(min(color, vec3(30.0)), sure);
}

// What the baked reflection probes around a point see along a direction: their colour, and how much
// they count (0: none here, the sky then). The ray is followed to the probe's box, so that what it
// reflects is where it is in the room, not as seen from the probe's centre.
vec4 ProbeReflection(FrameData frame, vec3 position, vec3 direction, float roughness)
{
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (uint i = 0u; i < frame.probes.y && total < 0.999; ++i)
    {
        ReflectionProbe probe = tngProbes[frame.probes.x].items[i];
        vec3 lo = probe.boxMin.xyz, hi = probe.boxMax.xyz;
        if (any(lessThan(position, lo)) || any(greaterThan(position, hi)))
            continue;
        // Fully in, less near its sides.
        vec3 inside = min(position - lo, hi - position);
        float weight = clamp(min(inside.x, min(inside.y, inside.z)) / probe.boxMin.w, 0.0, 1.0);
        weight *= 1.0 - total;   // (the first ones in the list come first)
        // Where the ray leaves the box.
        vec3 far = max((hi - position) / direction, (lo - position) / direction);
        float leave = min(far.x, min(far.y, far.z));
        vec3 seen = normalize(position + direction * leave - probe.center.xyz);
        vec2 uv = vec2(atan(seen.x, -seen.z) / 6.2831853 + 0.5, acos(clamp(seen.y, -1.0, 1.0)) / 3.14159265);
        vec3 color = SampleTextureLod(probe.texture.x, frame.probes.z, uv, roughness * probe.center.w).rgb * probe.boxMax.w;
        sum += color * weight;
        total += weight;
    }
    return vec4(total > 0.0 ? sum / total : vec3(0.0), total);
}

#endif
