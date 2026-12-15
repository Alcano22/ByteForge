#include "ByteForge/Mesh.hlsl"

MeshVertexOutput VSMain(MeshVertexInput input) { return MeshVertex(input); }

float3 ShadeError(MeshVertexOutput input) { return float3(1.0, 0.0, 1.0); }

BYTEFORGE_MESH_FRAGMENT(ShadeError)
