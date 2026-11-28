#version 450

// Try it: while the Sandbox runs, change the colour below and save.
// The shader is recompiled in the background and swapped in live.

layout(location = 0) in vec3 inColor;
layout(location = 0) out vec4 outFragColor;

void main()
{
    outFragColor = vec4(inColor, 1.0);
}
