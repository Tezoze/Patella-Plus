// Page.frag: Quad.frag for the mods' pages. Their letters have the colours of the client's own text: TGraphics multiplies the
// font's grey by the colour, divides by 256 and cuts, where a product of two colours from 0 to 1 is divided by 255 and rounded.
#version 450

layout(set = 0, binding = 0) uniform sampler2D Texture;

layout(location = 0) in vec2 TexCoord;
layout(location = 1) in vec4 Color;
layout(location = 2) flat in uint IsLetter;

layout(location = 0) out vec4 Result;

void main()
{
	vec4 Texel = texture(Texture, TexCoord);
	vec4 Product = Texel * Color;
	if (IsLetter != 0u)
		Product.rgb = floor(round(Texel.rgb * 255.0) * round(Color.rgb * 255.0) / 256.0) / 255.0;
	if (Product.a == 0.0)
		discard;
	Result = Product;
}
