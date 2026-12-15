#include "sceneconstants.hlsli"

#define GROUP_SIZE 8

static const uint MAX_CLIPMAP_LEVELS = 12;

struct ClipmapLevelInfo
{
    float4 HeightmapUVExtents;
    //uint NumLevels;
    //uint StartUnit[MAX_CLIPMAP_LEVELS];
};

cbuffer Constants : register(b0)
{
    ClipmapLevelInfo ClipmapInfo;
    uint HeightmapTextureDescriptorIndex;
    uint VertexBufferDescriptorIndex;
    uint IndexBufferDescriptorIndex;
    uint IndirectArgsBufferDescriptorIndex;
    uint TerrainMeshCountersBufferDescriptorIndex;
    uint _padding[3];
}

SamplerState g_SamplerPointClamp : register(s0);
SamplerState g_SamplerBilinearClamp : register(s1);

struct IndirectArgs
{
    uint IndexCount;
    uint InstanceCount;
    uint StartIndex;
    int BaseVertex;
    uint StartInstance;
};

#define TOP_GRID_EXTENSION 256 //How many unit patches the terrain is composed of at top level
#define TOP_GRID_RESOLUTION 10 //Meters between vertices

static const uint GROUP_PATCH_SIDE_VERTS = 256 / 8 * 2 + 1;
static const uint GROUP_PATCH_VERTS = GROUP_PATCH_SIDE_VERTS*GROUP_PATCH_SIDE_VERTS;
static const uint GROUP_PATCH_INDICES = (256 / 8) * (256 / 8) * 24;//Each unit has 8 tris = 24 indices

groupshared float3 GroupVerts[GROUP_PATCH_VERTS];
groupshared uint GroupIndices[GROUP_PATCH_INDICES];
groupshared float3 GridOffset;
groupshared uint BaseVertexIdx;
groupshared uint BaseIndexIdx;

[numthreads(GROUP_SIZE, GROUP_SIZE, 1)]
void MainCS(uint3 dispatchThreadID : SV_DispatchThreadID, uint3 groupID : SV_GroupID, uint3 groupThreadID : SV_GroupThreadID , uint groupIdx: SV_GroupIndex)
{
    Texture2D<float> Heightmap = ResourceDescriptorHeap[HeightmapTextureDescriptorIndex];
    RWBuffer<float3> VertexBuffer = ResourceDescriptorHeap[VertexBufferDescriptorIndex];
    RWBuffer<uint> IndexBuffer = ResourceDescriptorHeap[IndexBufferDescriptorIndex];
    RWStructuredBuffer<IndirectArgs> IndirectArgsBuffer = ResourceDescriptorHeap[IndirectArgsBufferDescriptorIndex];
    RWBuffer<uint> TerrainMeshCountersBuffer = ResourceDescriptorHeap[TerrainMeshCountersBufferDescriptorIndex]; //0: vertex count, 1: index count
    //Determine height of the camera above terrain to know how many clipmaps and at what distance every clipmap level starts
    
    if(groupIdx == 0)
    {
        //We always render the terrain at the position of the camera. We offset the vertices of the mesh so they align with the global virtual grid
        float4 CamWorldPos = mul(SceneConstants.InvView, float4(0, 0, 0, 1));
        int3 GridAlignedCamWorldPos = CamWorldPos.xyz / TOP_GRID_RESOLUTION;
        GridOffset = CamWorldPos.xyz - GridAlignedCamWorldPos;
    }
    
    GroupMemoryBarrierWithGroupSync();
    
    //Generate vertices and indices for the unit we need to process
    float PatchTopLeftCoordX = ((groupID.x * GROUP_SIZE + groupThreadID.x) - (TOP_GRID_EXTENSION / 2)) * TOP_GRID_RESOLUTION - GridOffset.x;
    float PatchTopLeftCoordY = ((groupID.y * GROUP_SIZE + groupThreadID.y) - (TOP_GRID_EXTENSION / 2)) * TOP_GRID_RESOLUTION - GridOffset.y;
    
    //We only need to add top left-vertices (total 4 verts per unit) except for the last group of threads that add a total of 9
    uint VertLocalXIdx = groupThreadID.x * 2 + groupID.x * GROUP_SIZE * 2;
    uint VertLocalYIdx = groupThreadID.y * 2 + groupID.y * GROUP_SIZE * 2;
    float Height = Heightmap.SampleLevel(g_SamplerBilinearClamp, float2(PatchTopLeftCoordX, PatchTopLeftCoordY) / (TOP_GRID_EXTENSION * TOP_GRID_RESOLUTION), 0).r;
    uint VertIdx = VertLocalYIdx * GROUP_SIZE * 2 + 1 + VertLocalXIdx;
    GroupVerts[VertIdx] = float3(PatchTopLeftCoordX, PatchTopLeftCoordY, Height);
    VertIdx = VertLocalYIdx * GROUP_SIZE * 2 + 1 + VertLocalXIdx;
    GroupVerts[VertIdx] = float3(PatchTopLeftCoordX + TOP_GRID_RESOLUTION, PatchTopLeftCoordY, Height);
    VertIdx = VertLocalYIdx * GROUP_SIZE * 2 + 1 + VertLocalXIdx;
    GroupVerts[VertIdx] = float3(PatchTopLeftCoordX + TOP_GRID_RESOLUTION, PatchTopLeftCoordY + TOP_GRID_RESOLUTION, Height);
    VertIdx = VertLocalYIdx * GROUP_SIZE * 2 + 1 + VertLocalXIdx;
    GroupVerts[VertIdx] = float3(PatchTopLeftCoordX, PatchTopLeftCoordY + TOP_GRID_RESOLUTION, Height);
    
    
    GroupMemoryBarrierWithGroupSync();
    
    if (groupIdx == 0)
    {
        TerrainMeshCountersBuffer.InterlockedAdd(0, GROUP_PATCH_VERTS, BaseVertexIdx);
        TerrainMeshCountersBuffer.InterlockedAdd(1, GROUP_PATCH_INDICES, BaseIndexIdx);
    }
    

    //Copy verts and indices from groupshared memory to global vertex and index buffer, we can do this in parallel
    for(uint = groupI 
    
}