#version 450
#include "frame.glsl"

layout(location = 0) in vec3 inDirection;
layout(location = 0) out vec4 outColor;

float Hash(vec3 p)
{
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}

void main()
{
    vec3 d = normalize(inDirection);
    vec3 color = SkyColor(d);
    float night = frame.sunDirection.w;
    if (frame.zenith.w < 0.5)
    {
        // The sun, a soft round disc.
        float sun = dot(d, frame.sunDirection.xyz);
        color += frame.sunLight.rgb * (smoothstep(0.9988, 0.9993, sun) * 6.0 + pow(max(sun, 0.0), 220.0) * 0.5);

        // The ring of the world: beds of dust across the sky, as in the rocks below.
        vec3 axis = normalize(vec3(0.55, 0.62, 0.56));
        float height = dot(d, axis);
        float across = (height - 0.10) / 0.13;
        if (across > 0.0 && across < 1.0)
        {
            float beds = 0.55 + 0.45 * sin(across * 34.0 + sin(across * 11.0) * 2.0);
            float edge = smoothstep(0.0, 0.08, across) * smoothstep(1.0, 0.86, across);
            float gap = 1.0 - smoothstep(0.03, 0.0, abs(across - 0.62));
            vec3 dust = mix(vec3(0.95, 0.72, 0.62), vec3(0.62, 0.66, 0.95), across);
            color += dust * beds * edge * gap * mix(0.07, 0.20, night) * smoothstep(-0.02, 0.25, d.y);
        }

        if (night > 0.01 && d.y > -0.05)
        {
            vec3 cell = floor(d * 190.0);
            float star = step(0.9972, Hash(cell + 400.0));
            float twinkle = 0.6 + 0.4 * sin(frame.eye.w * 2.0 + cell.x * 3.1 + cell.y);
            color += vec3(0.85, 0.9, 1.0) * star * twinkle * night * smoothstep(0.0, 0.3, d.y) * 0.7;
        }
    }
    outColor = vec4(color, 1.0);
}
