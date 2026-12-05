#version 450

#include "global_descriptors.glsl"

layout( scalar, push_constant ) uniform RmlPushConstants
{
    mat4 transform;
    uint64_t vertexAddress;
    vec2 translation;
    uint textureIndex;
    uint _padding;
} drawData;

layout( location = 0 ) in vec2 inUV;
layout( location = 1 ) in vec4 inColor;
layout( location = 0 ) out vec4 outColor;

void main()
{
    vec4 color = inColor;
    if ( drawData.textureIndex != PG_INVALID_TEXTURE_INDEX ) 
        color *= SampleTexture2D( drawData.textureIndex, SAMPLER_BILINEAR, inUV );
    
    outColor = color;
}
