// Shared helpers. Editing this file hot reloads every shader that includes it.
//
// Conventions (identical on every backend):
//   - right-handed world, camera looks down -Z
//   - NDC is Y-up (the Vulkan backend flips its viewport)
//   - clip-space depth is [0, 1]

#ifndef COMMON_GLSL
#define COMMON_GLSL

mat4 translate(vec3 t)
{
    mat4 m = mat4(1.0);
    m[3] = vec4(t, 1.0);
    return m;
}

mat4 rotateX(float a)
{
    float c = cos(a), s = sin(a);
    return mat4(1, 0, 0, 0,
                0, c, s, 0,
                0,-s, c, 0,
                0, 0, 0, 1);
}

mat4 rotateY(float a)
{
    float c = cos(a), s = sin(a);
    return mat4(c, 0,-s, 0,
                0, 1, 0, 0,
                s, 0, c, 0,
                0, 0, 0, 1);
}

// Right-handed perspective, depth mapped to [0, 1].
mat4 perspective(float fovY, float aspect, float zNear, float zFar)
{
    float f = 1.0 / tan(fovY * 0.5);
    mat4 m = mat4(0.0);
    m[0][0] = f / aspect;
    m[1][1] = f;
    m[2][2] = zFar / (zNear - zFar);
    m[2][3] = -1.0;
    m[3][2] = (zNear * zFar) / (zNear - zFar);
    return m;
}

#endif
