#version 450

// One triangle covering the screen (draw 3 vertices, no vertex buffer).
// uv (0, 0) is the top-left of the target, like texture row 0.

layout(location = 0) out vec2 outUV;

void main()
{
    vec2 uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    outUV = uv;
    gl_Position = vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);   // NDC is Y-up
}
