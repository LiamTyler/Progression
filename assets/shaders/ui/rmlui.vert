#version 450

#include "common.glsl"

struct RmlVertex
{
    vec2 position;
    uint packedColor;
    vec2 uv;
};

DEFINE_STANDARD_BUFFER_REFERENCE( 4, RmlVertexBuffer, RmlVertex );

layout( scalar, push_constant ) uniform RmlPushConstants
{
    mat4 transform;
    uint64_t vertexAddress;
    vec2 translation;
    uint textureIndex;
    uint _padding;
} drawData;

layout( location = 0 ) out vec2 outUV;
layout( location = 1 ) out vec4 outColor;

void main()
{
    RmlVertexBuffer vertices = RmlVertexBuffer( drawData.vertexAddress );
    RmlVertex vertex = vertices.data[gl_VertexIndex];
    gl_Position = drawData.transform * vec4( vertex.position + drawData.translation, 0.0, 1.0 );
    outUV = vertex.uv;
    outColor = unpackUnorm4x8( vertex.packedColor );
}
