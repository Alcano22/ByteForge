#include "ByteForge/Sprite.hlsl"

SpriteVertexOutput VSMain(SpriteVertexInput input)
{
    return SpriteVertex(input);
}

float4 Shade(SpriteVertexOutput input)
{
    return float4(1.0, 0.0, 1.0, 1.0);
}

BYTEFORGE_SPRITE_FRAGMENT(Shade)
