#version 330 core

in vec2 uv1;
in vec4 color;

out vec4 fragColor;

// GLSL ES 3.00 (WebGL 2) does not allow sampler types inside structs, so the
// former Material struct is inlined. C++ code never set these uniforms.
uniform sampler2D diffuse0;

void main()
{
    vec4 texColor = texture(diffuse0, uv1) * color;
    fragColor = texColor;
}
