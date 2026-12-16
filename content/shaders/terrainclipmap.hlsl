// Fixed topology terrain grid. One thread writes one final vertex (position, normal, tangent, uv)
// straight to the vertex buffer, so the same buffer can be used for rasterization and for BLAS builds.
// Vertex layout: Position (float3) @0, Normal (float3) @12, Tangent (float4) @24, UV (float2) @40

#define GROUP_SIZE 8

cbuffer Constants : register(b0)
{
	uint HeightmapTextureDescriptorIndex;
	uint VertexBufferDescriptorIndex;
	uint GridResolution;
	uint VertexStride;
	float CellSize;
	float HeightScale;
	float HeightmapWorldSize;
	float HeightOffset;
	float2 GridCenter;
	uint LevelCount;
	uint _pad2;
}

SamplerState g_SamplerPointClamp : register(s0);
SamplerState g_SamplerBilinearClamp : register(s1);

static const float UV_METERS = 8.0f; // Meters covered by one repetition of the material textures

float SampleHeight(Texture2D<float> heightmap, float2 worldXZ)
{
	float2 uv = worldXZ / HeightmapWorldSize + 0.5f;
	return heightmap.SampleLevel(g_SamplerBilinearClamp, uv, 0) * HeightScale;
}

[numthreads(GROUP_SIZE, GROUP_SIZE, 1)]
void MainCS(uint3 dispatchThreadID : SV_DispatchThreadID)
{
	uint level = dispatchThreadID.z;
	if (dispatchThreadID.x >= GridResolution || dispatchThreadID.y >= GridResolution || level >= LevelCount)
	{
		return;
	}

	Texture2D<float> Heightmap = ResourceDescriptorHeap[HeightmapTextureDescriptorIndex];
	RWByteAddressBuffer VertexBuffer = ResourceDescriptorHeap[VertexBufferDescriptorIndex];

	// Every level doubles the cell size. All levels share the same center and resolution
	float cellSize = CellSize * float(1u << level);

	// Collapse the border of every level that has a coarser level around it. Odd vertices along the border move onto
	// their lower even neighbor, which sits on the coarser level's lattice. The triangles between them become
	// degenerate, so there are no T-junctions and position, normal and uv match the neighbor exactly
	uint2 gridPos = dispatchThreadID.xy;
	if (level + 1 < LevelCount)
	{
		uint last = GridResolution - 1;
		bool onXBorder = (gridPos.x == 0 || gridPos.x == last);
		bool onYBorder = (gridPos.y == 0 || gridPos.y == last);
		if (onXBorder && (gridPos.y & 1))
		{
			gridPos.y -= 1;
		}
		else if (onYBorder && (gridPos.x & 1))
		{
			gridPos.x -= 1;
		}
	}

	float2 localXZ = (float2(gridPos) - float(GridResolution - 1) * 0.5f) * cellSize;
	float2 worldXZ = GridCenter + localXZ;

	float height = SampleHeight(Heightmap, worldXZ);

	// Central differences for the normal
	float hL = SampleHeight(Heightmap, worldXZ - float2(cellSize, 0));
	float hR = SampleHeight(Heightmap, worldXZ + float2(cellSize, 0));
	float hD = SampleHeight(Heightmap, worldXZ - float2(0, cellSize));
	float hU = SampleHeight(Heightmap, worldXZ + float2(0, cellSize));

	float3 tangent = normalize(float3(2.0f * cellSize, hR - hL, 0.0f));
	float3 bitangent = normalize(float3(0.0f, hU - hD, 2.0f * cellSize));
	float3 normal = normalize(cross(bitangent, tangent));

	uint vertexIndex = level * GridResolution * GridResolution + dispatchThreadID.y * GridResolution + dispatchThreadID.x;
	uint byteOffset = vertexIndex * VertexStride;

	VertexBuffer.Store3(byteOffset + 0, asuint(float3(worldXZ.x, height + HeightOffset, worldXZ.y)));
	VertexBuffer.Store3(byteOffset + 12, asuint(normal));
	VertexBuffer.Store4(byteOffset + 24, asuint(float4(tangent, 1.0f)));
	VertexBuffer.Store2(byteOffset + 40, asuint(worldXZ / UV_METERS));
}
