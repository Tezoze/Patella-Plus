// Page.vert: the mods' pages (TPageVertex, platform/Surface.h). Positions are pixels of the target after the move by
// PC.Translation; the colour and the texture are premultiplied.
#version 450
#extension GL_GOOGLE_include_directive : require
#include "Constants.glsl"

layout(location = 0) in vec2 Position;
layout(location = 1) in vec2 TexCoord;
layout(location = 2) in vec4 Color;
layout(location = 3) in uint IsLetter;

layout(location = 0) out vec2 OutTexCoord;
layout(location = 1) out vec4 OutColor;
layout(location = 2) flat out uint OutIsLetter;

void main()
{
	gl_Position = vec4((Position + PC.Translation) * PC.Scale - 1.0, 0.0, 1.0);
	OutTexCoord = TexCoord;
	OutColor = Color;
	OutIsLetter = IsLetter;
}
