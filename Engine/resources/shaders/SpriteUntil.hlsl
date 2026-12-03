// @domain Sprite

#include "ByteForge/Sprite.hlsl"

[[vk::binding(0, 1)]] Texture2D u_Texture;
[[vk::binding(1, 1)]] SamplerState u_TextureSampler;

[[vk::binding(2, 1)]] cbuffer MaterialUBO
{
    // @color @default(1, 1, 1, 1) @tooltip Multiplied with the sprite's texture and the Sprite Renderer's color
    float4 u_Tint;
};

SpriteVertexOutput VSMain(SpriteVertexInput input)
{
    return SpriteVertex(input);
}

float4 Shade(SpriteVertexOutput input)
{
    return u_Texture.Sample(u_TextureSampler, input.UV) * input.Color * u_Tint;
}

BYTEFORGE_SPRITE_FRAGMENT(Shade)
