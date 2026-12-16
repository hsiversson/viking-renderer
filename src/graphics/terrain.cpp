#include "terrain.h"

#include "material.h"
#include "view.h"

namespace vkr::Graphics
{
	bool Terrain::Init()
	{
		Render::Device* device = Render::GetDevice();

		// Position must be first since the BLAS reads positions at offset 0 with the vertex stride.
		// The terrain compute shader hardcodes this layout (position 0, normal 12, tangent 24, uv 40).
		m_VertexLayout = {};
		m_VertexLayout.InsertAttribute(Render::VertexAttribute::TYPE_POSITION, Render::FORMAT_RGB32_FLOAT);
		m_VertexLayout.InsertAttribute(Render::VertexAttribute::TYPE_NORMAL, Render::FORMAT_RGB32_FLOAT);
		m_VertexLayout.InsertAttribute(Render::VertexAttribute::TYPE_TANGENT, Render::FORMAT_RGBA32_FLOAT);
		m_VertexLayout.InsertAttribute(Render::VertexAttribute::TYPE_UV, Render::FORMAT_RG32_FLOAT);

		// Procedural heightmap for now
		{
			constexpr uint32_t heightmapSize = 512;
			std::vector<float> heights(heightmapSize * heightmapSize);
			for (uint32_t y = 0; y < heightmapSize; ++y)
			{
				for (uint32_t x = 0; x < heightmapSize; ++x)
				{
					const float fx = float(x) / heightmapSize * 6.2831853f;
					const float fy = float(y) / heightmapSize * 6.2831853f;
					heights[y * heightmapSize + x] = 0.5f + 0.25f * sinf(fx * 2.0f) * cosf(fy * 3.0f) + 0.15f * sinf(fx * 7.0f + fy * 5.0f) + 0.05f * sinf(fx * 19.0f) * sinf(fy * 23.0f);
				}
			}

			Render::TextureDesc heightmapDesc;
			heightmapDesc.m_Size = Vector3u(heightmapSize, heightmapSize, 1);
			heightmapDesc.m_MipLevels = 1;
			heightmapDesc.m_Format = Render::FORMAT_R32_FLOAT;
			heightmapDesc.m_Name = "Terrain Heightmap";

			Render::TextureData heightmapData;
			Render::TextureData::Subresource& subresource = heightmapData.m_Subresources.emplace_back();
			subresource.m_RowPitch = heightmapSize * sizeof(float);
			subresource.m_SlicePitch = subresource.m_RowPitch * heightmapSize;
			subresource.m_Data.resize(subresource.m_SlicePitch);
			memcpy(subresource.m_Data.data(), heights.data(), subresource.m_SlicePitch);

			m_Heightmap = device->CreateTexture(heightmapDesc, &heightmapData);
			if (!m_Heightmap)
				return false;
			m_HeightmapView = device->CreateTextureView(Render::TextureViewDesc{}, m_Heightmap);
		}

		// Fixed topology index buffer. Level 0 is a full grid, the other levels are rings that skip the area covered by the previous level
		{
			static_assert((GRID_RESOLUTION - 1) % 4 == 0, "The hole of a ring level must align to the vertex lattice");
			constexpr uint32_t numCells = GRID_RESOLUTION - 1;
			constexpr uint32_t holeStart = numCells / 4;
			constexpr uint32_t holeEnd = numCells - numCells / 4;

			std::vector<uint32_t> indices;
			indices.reserve(NUM_LEVELS * numCells * numCells * 6);
			for (uint32_t level = 0; level < NUM_LEVELS; ++level)
			{
				const uint32_t levelBase = level * GRID_RESOLUTION * GRID_RESOLUTION;
				for (uint32_t y = 0; y < numCells; ++y)
				{
					for (uint32_t x = 0; x < numCells; ++x)
					{
						if (level > 0 && x >= holeStart && x < holeEnd && y >= holeStart && y < holeEnd)
							continue;

						const uint32_t i0 = levelBase + y * GRID_RESOLUTION + x;
						const uint32_t i1 = i0 + 1;
						const uint32_t i2 = i0 + GRID_RESOLUTION;
						const uint32_t i3 = i2 + 1;
						indices.push_back(i0);
						indices.push_back(i2);
						indices.push_back(i1);
						indices.push_back(i1);
						indices.push_back(i2);
						indices.push_back(i3);
					}
				}
			}

			Render::BufferDesc indexBufferDesc;
			indexBufferDesc.m_ElementSize = sizeof(uint32_t);
			indexBufferDesc.m_ElementCount = uint32_t(indices.size());
			indexBufferDesc.m_Format = Render::FORMAT_R32_UINT;
			indexBufferDesc.m_CpuWritable = true;
			indexBufferDesc.m_Name = "Terrain Index Buffer";
			m_IndexBuffer = device->CreateBuffer(indexBufferDesc, uint32_t(indices.size() * sizeof(uint32_t)), indices.data());
			if (!m_IndexBuffer)
				return false;

			Render::BufferViewDesc indexViewDesc;
			indexViewDesc.m_Usage = Render::BUFFER_VIEW_USAGE_RAW;
			indexViewDesc.m_ElementCount = uint32_t(indices.size() * sizeof(uint32_t));
			indexViewDesc.m_ElementSize = 1;
			indexViewDesc.m_Format = Render::FORMAT_UNKNOWN;
			m_IndexBufferView = device->CreateBufferView(indexViewDesc, m_IndexBuffer);
		}

		// Vertex buffer, written every frame by the compute shader
		{
			const uint32_t stride = m_VertexLayout.GetStride();
			const uint32_t numVertices = GRID_RESOLUTION * GRID_RESOLUTION * NUM_LEVELS;

			for (uint32_t i = 0; i < NUM_BUFFERS; ++i)
			{
				Render::BufferDesc vertexBufferDesc;
				vertexBufferDesc.m_ElementSize = stride;
				vertexBufferDesc.m_ElementCount = numVertices;
				vertexBufferDesc.m_Writable = true;
				vertexBufferDesc.m_Name = "Terrain Vertex Buffer";
				m_VertexBuffer[i] = device->CreateBuffer(vertexBufferDesc);
				if (!m_VertexBuffer[i])
					return false;

				Render::BufferViewDesc vertexViewDesc;
				vertexViewDesc.m_Usage = Render::BUFFER_VIEW_USAGE_RAW;
				vertexViewDesc.m_ElementCount = numVertices * stride;
				vertexViewDesc.m_ElementSize = 1;
				vertexViewDesc.m_Format = Render::FORMAT_UNKNOWN;
				m_VertexBufferView[i] = device->CreateBufferView(vertexViewDesc, m_VertexBuffer[i]);

				vertexViewDesc.m_Usage = Render::BUFFER_VIEW_USAGE_RAW_RW;
				m_VertexBufferRWView[i] = device->CreateBufferView(vertexViewDesc, m_VertexBuffer[i]);

				m_BLAS[i] = MakeRef<Render::BLAS>();
			}
		}

		// Material
		{
			Ref<Render::Texture> baseColor = device->LoadTexture(SystemPaths::GetInContentDirectory(CONTENT_DIRECTORY_ENGINE, "textures/terrain/T_sfjmafua_2K_B.png"));
			Ref<Render::Texture> normal = device->LoadTexture(SystemPaths::GetInContentDirectory(CONTENT_DIRECTORY_ENGINE, "textures/terrain/T_sfjmafua_2K_N.png"));
			Ref<Render::Texture> orm = device->LoadTexture(SystemPaths::GetInContentDirectory(CONTENT_DIRECTORY_ENGINE, "textures/terrain/T_sfjmafua_2K_ORM.png"));
			if (!baseColor || !normal || !orm)
				return false;

			// No emission
			Render::TextureDesc blackDesc;
			blackDesc.m_MipLevels = 1;
			blackDesc.m_Format = Render::FORMAT_RGBA8_UNORM;
			blackDesc.m_Name = "Terrain Black";
			Render::TextureData blackData;
			Render::TextureData::Subresource& blackSub = blackData.m_Subresources.emplace_back();
			blackSub.m_RowPitch = 4;
			blackSub.m_SlicePitch = 4;
			blackSub.m_Data = { 0, 0, 0, 255 };
			Ref<Render::Texture> black = device->CreateTexture(blackDesc, &blackData);
			if (!black)
				return false;

			MaterialDesc materialDesc = {};
			const auto AddTexture = [&](const char* paramName, const Ref<Render::Texture>& texture)
			{
				std::pair<MaterialParameterDesc, MaterialParameterValue> param;
				param.first = { paramName, MaterialParameterType::Texture };
				param.second = device->CreateTextureView(Render::TextureViewDesc{}, texture);
				materialDesc.m_Parameters.push_back(param);
			};
			AddTexture("albedoTexture", baseColor);
			AddTexture("normalTexture", normal);
			AddTexture("materialTexture", orm);
			AddTexture("emissiveTexture", black);
			materialDesc.m_WriteVelocity = false;
			materialDesc.m_TwoSided = true;
			materialDesc.m_FrontCounterClockwise = false;

			Ref<Material> material = MakeRef<Material>();
			if (!material->Init(m_VertexLayout, materialDesc))
				return false;
			m_TerrainMaterial = MakeRef<MaterialInstance>(material);
		}

		return true;
	}

	bool TerrainRenderer::Init()
	{
		Render::Device* device = Render::GetDevice();

		m_ClipmapMeshCS = device->CreateShader(SystemPaths::GetInContentDirectory(CONTENT_DIRECTORY_ENGINE, "shaders/terrainclipmap.hlsl"), L"MainCS", vkr::Render::SHADER_STAGE_COMPUTE);
		Render::PipelineStateDesc terrainClipmapPSODesc = Render::PipelineStateDesc(Render::PIPELINE_STATE_TYPE_COMPUTE);
		terrainClipmapPSODesc.Compute.m_ComputeShader = m_ClipmapMeshCS.get();
		m_ClipmapMeshPSO = device->CreatePipelineState(terrainClipmapPSODesc);

		return true;
	}

	void TerrainRenderer::GenerateClipmapMesh(View* view)
	{
		ViewRenderData& renderData = view->GetMutableRenderData();
		Render::Context* ctx = Render::Context::GetCurrentContext();

		ctx->ClearStateCache();

		VKR_CONTEXT_EVENT_FUNCTION(ctx);

		{
			Render::BufferBarrierDesc barrierDesc;
			barrierDesc.m_Buffer = renderData.m_TerrainData.TerrainVB.get();
			barrierDesc.m_TargetSync = Render::RESOURCE_STATE_SYNC_COMPUTE;
			barrierDesc.m_TargetAccess = Render::RESOURCE_STATE_ACCESS_READ_WRITE_RESOURCE;
			ctx->BufferBarrier(barrierDesc);
		}

		{
			Render::TextureBarrierDesc barrierDesc;
			barrierDesc.m_Texture = renderData.m_TerrainData.TerrainHeightmap.get();
			barrierDesc.m_TargetSync = Render::RESOURCE_STATE_SYNC_COMPUTE;
			barrierDesc.m_TargetLayout = Render::RESOURCE_STATE_LAYOUT_READ;
			barrierDesc.m_TargetAccess = Render::RESOURCE_STATE_ACCESS_READ_RESOURCE;
			ctx->TextureBarrier(1, &barrierDesc);
		}

		ctx->BindPipelineState(m_ClipmapMeshPSO.get());

		struct TerrainClipmapGenConstantData
		{
			uint32_t heightmapTextureDescriptorIndex;
			uint32_t vertexBufferDescriptorIndex;
			uint32_t gridResolution;
			uint32_t vertexStride;
			float cellSize;
			float heightScale;
			float heightmapWorldSize;
			float heightOffset;
			Vector2f gridCenter;
			uint32_t levelCount;
			uint32_t _pad2;
		};

		// The grids follow the camera, snapped to the coarsest cell size so every level stays aligned to the next one's lattice
		const float snapSize = Terrain::CELL_SIZE * float(1u << (Terrain::NUM_LEVELS - 1));
		const float cameraX = renderData.m_CameraData.CameraWorldMatrix[9];
		const float cameraZ = renderData.m_CameraData.CameraWorldMatrix[11];

		TerrainClipmapGenConstantData constantData = {};
		constantData.heightmapTextureDescriptorIndex = renderData.m_TerrainData.TerrainHeightmapView->GetIndex();
		constantData.vertexBufferDescriptorIndex = renderData.m_TerrainData.TerrainVBRWView->GetIndex();
		constantData.gridResolution = Terrain::GRID_RESOLUTION;
		constantData.vertexStride = renderData.m_TerrainData.TerrainVB->GetDesc().m_ElementSize;
		constantData.cellSize = Terrain::CELL_SIZE;
		constantData.heightScale = renderData.m_TerrainData.TerrainHeightScale;
		constantData.heightOffset = renderData.m_TerrainData.TerrainHeightOffset;
		constantData.heightmapWorldSize = Terrain::HEIGHTMAP_WORLD_SIZE;
		constantData.gridCenter = Vector2f(floorf(cameraX / snapSize) * snapSize, floorf(cameraZ / snapSize) * snapSize);
		constantData.levelCount = Terrain::NUM_LEVELS;

		ctx->BindLocalConstantBuffer(sizeof(TerrainClipmapGenConstantData), &constantData, 0);

		ctx->DispatchThreads(Vector3u(Terrain::GRID_RESOLUTION, Terrain::GRID_RESOLUTION, Terrain::NUM_LEVELS));

		{
			Render::BufferBarrierDesc barrierDesc;
			barrierDesc.m_Buffer = renderData.m_TerrainData.TerrainVB.get();
			barrierDesc.m_TargetSync = Render::RESOURCE_STATE_SYNC_ALL;
			barrierDesc.m_TargetAccess = Render::RESOURCE_STATE_ACCESS_READ_RESOURCE;
			ctx->BufferBarrier(barrierDesc);
		}

		//The BLAS is rebuilt from the new vertices once this compute work is done
		Render::RaytracingGeometryDesc terrainGeomDesc = { renderData.m_TerrainData.TerrainVB, renderData.m_TerrainData.TerrainIB };
		renderData.m_BLASUpdateQueue.push_back(MakeRef<Graphics::BLASUpdateRequest>(Graphics::BLASUpdateRequest{ renderData.m_TerrainData.TerrainBLAS, terrainGeomDesc }));
	}

	TerrainSceneObject::TerrainSceneObject(Ref<Terrain> terrain):
		m_Terrain(terrain)
	{
	}

	void TerrainSceneObject::CollectRenderObjects(ViewRenderData& renderData, const std::unordered_map<Material*, uint32_t>& hitGroupLibrary)
	{
		Graphics::RenderObject obj;
		InstanceData data;
		data.m_Transform = Mat44::Identity();
		data.m_PrevTransform = Mat44::Identity();
		data.m_MaterialID = m_Terrain->m_TerrainMaterial->GatherMaterialData(renderData.m_MaterialDataBuffer);
		//Fill up instance data with RT specific info
		const uint32_t bufferIndex = uint32_t(renderData.m_FrameIndex % Terrain::NUM_BUFFERS);
		data.m_VertexBufferDescriptorIndex = m_Terrain->m_VertexBufferView[bufferIndex]->GetIndex();
		data.m_VertexStride = m_Terrain->m_VertexLayout.GetStride();
		data.m_VertexPositionByteOffset = m_Terrain->m_VertexLayout.GetByteOffset(Render::VertexAttribute::TYPE_POSITION, 0);
		data.m_VertexNormalByteOffset = m_Terrain->m_VertexLayout.GetByteOffset(Render::VertexAttribute::TYPE_NORMAL, 0);
		data.m_VertexTangentByteOffset = m_Terrain->m_VertexLayout.GetByteOffset(Render::VertexAttribute::TYPE_TANGENT, 0);
		data.m_VertexUVByteOffset = m_Terrain->m_VertexLayout.GetByteOffset(Render::VertexAttribute::TYPE_UV, 0);
		data.m_IndexBufferDescriptorIndex = m_Terrain->m_IndexBufferView->GetIndex();
		data.m_IndexStride = GetFormatBytesPerPixel(m_Terrain->m_IndexBuffer->GetDesc().m_Format);
		uint8_t* genericdata = (uint8_t*)&data;
		//Serialize instance data into byte buffer
		obj.m_InstanceDataIndex = renderData.m_InstanceData.size();
		renderData.m_InstanceData.insert(renderData.m_InstanceData.end(), genericdata, genericdata + sizeof(InstanceData));
		//======================================
		renderData.m_TotalInstanceCount++;
		obj.m_VB = m_Terrain->m_VertexBuffer[bufferIndex];
		obj.m_IB = m_Terrain->m_IndexBuffer;
		obj.m_Topology = Render::PrimitiveTopology::PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		obj.m_VertexLayout = m_Terrain->m_VertexLayout;
		obj.m_Material = m_Terrain->m_TerrainMaterial.get();
		renderData.m_VisibleMeshes.push_back(obj);

		Render::RaytracingInstanceDesc rtInstanceDesc = {};
		rtInstanceDesc.m_BLAS = m_Terrain->m_BLAS[bufferIndex];
		rtInstanceDesc.m_InstanceId = obj.m_InstanceDataIndex;
		rtInstanceDesc.m_Transform = data.m_Transform;
		rtInstanceDesc.m_HitGroupIndex = hitGroupLibrary.at(m_Terrain->m_TerrainMaterial->GetMaterial());
		renderData.m_RaytracingInstances.push_back(rtInstanceDesc);
	}

	void TerrainSceneObject::GatherMaterials(std::unordered_set<Material*>& outMaterials)
	{
		outMaterials.insert(m_Terrain->m_TerrainMaterial->GetMaterial());
	}

	void TerrainSceneObject::PrepareView(View* view)
	{
		ViewRenderData& prepareData = view->GetPrepareData();
		prepareData.m_TerrainData.TerrainHeightmap = m_Terrain->m_Heightmap;
		prepareData.m_TerrainData.TerrainHeightmapView = m_Terrain->m_HeightmapView;
		const uint32_t bufferIndex = uint32_t(prepareData.m_FrameIndex % Terrain::NUM_BUFFERS);
		prepareData.m_TerrainData.TerrainVB = m_Terrain->m_VertexBuffer[bufferIndex];
		prepareData.m_TerrainData.TerrainVBView = m_Terrain->m_VertexBufferView[bufferIndex];
		prepareData.m_TerrainData.TerrainVBRWView = m_Terrain->m_VertexBufferRWView[bufferIndex];
		prepareData.m_TerrainData.TerrainIB = m_Terrain->m_IndexBuffer;
		prepareData.m_TerrainData.TerrainIBView = m_Terrain->m_IndexBufferView;
		prepareData.m_TerrainData.TerrainBLAS = m_Terrain->m_BLAS[bufferIndex];
		prepareData.m_TerrainData.TerrainHeightScale = m_Terrain->m_HeightScale;
		prepareData.m_TerrainData.TerrainHeightOffset = m_Terrain->m_HeightOffset;
		prepareData.m_TerrainData.TerrainPresent = true;
	}
}
