#version 330 core

in vec2 baseUV;
in vec2 maskUV;
in vec4 color;

out vec4 fragColor;

uniform sampler2D baseTex;  // rainbow gradient
uniform sampler2D maskTex;  // white frame shape on black

void main()
{
    vec3 rainbow = texture(baseTex, baseUV).rgb;
    vec3 frame = texture(maskTex, maskUV).rgb;
    float mask = max(frame.r, max(frame.g, frame.b));
    fragColor = vec4(rainbow * mask * color.rgb * color.a, 0.0);
}
