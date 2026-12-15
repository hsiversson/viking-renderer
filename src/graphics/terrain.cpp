#include "terrain.h"

#include "material.h"
#include "view.h"

namespace vkr::Graphics
{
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
		ViewRenderTargets& renderTargets = view->GetRenderTargets();
		Render::Context* ctx = Render::Context::GetCurrentContext();

		ctx->ClearStateCache(); //Maybe we should do this somewhere else 

		//Issue a pass to regenerate the verts and indices of the terrain clipmap on the currently used mesh

		VKR_CONTEXT_EVENT_FUNCTION(ctx);

		{
			std::vector<Render::BufferBarrierDesc> barriers;
			{
				//Transition terrain VB, IB and indirect args buffer to be writable by the compute shader
				Render::BufferBarrierDesc barrierDesc;
				barrierDesc.m_Buffer = renderData.m_TerrainData.TerrainVB.get();
				barrierDesc.m_TargetSync = Render::RESOURCE_STATE_SYNC_COMPUTE;
				barrierDesc.m_TargetAccess = Render::RESOURCE_STATE_ACCESS_READ_WRITE_RESOURCE;
				barriers.push_back(barrierDesc);

				barrierDesc.m_Buffer = renderData.m_TerrainData.TerrainIB.get();
				barriers.push_back(barrierDesc);

				barrierDesc.m_Buffer = renderData.m_TerrainData.TerrainIndirectArgsBuffer.get();
				barriers.push_back(barrierDesc);
			}
			ctx->BufferBarrier(barriers.size(), barriers.data());
		}

		{
			std::vector<Render::TextureBarrierDesc> barriers;
			{
				//Transition heightmap to read
				Render::TextureBarrierDesc barrierDesc;
				barrierDesc.m_Texture = renderData.m_TerrainData.TerrainHeightmap.get();
				barrierDesc.m_TargetSync = Render::RESOURCE_STATE_SYNC_COMPUTE;
				barrierDesc.m_TargetLayout = Render::RESOURCE_STATE_LAYOUT_READ;
				barrierDesc.m_TargetAccess = Render::RESOURCE_STATE_ACCESS_READ_RESOURCE;
				barriers.push_back(barrierDesc);
			}
			ctx->TextureBarrier(barriers.size(), barriers.data());
		}

		ctx->BindPipelineState(m_ClipmapMeshPSO.get());

		struct ClipmapLevelInfo
		{
			Vector4f HeightmapUVBounds;
		};

		struct alignas(16) TerrainClipmapGenConstantData
		{
			ClipmapLevelInfo clipmapInfo;
			uint32_t heightmapTextureDescriptorIndex;
			uint32_t vertexBufferDescriptorIndex;
			uint32_t indexBufferDescriptorIndex;
			uint32_t indirectArgsBufferDescriptorIndex;
			uint32_t terrainMeshCountersBufferDescriptorIndex;
			uint32_t _pad[3];
		};

		Render::GetDevice()->GetTempBuffer

		TerrainClipmapGenConstantData constantData;
		constantData.clipmapInfo.HeightmapBounds = 
		constantData.heightmapTextureDescriptorIndex = renderData.m_TerrainData.TerrainHeightmapView->GetIndex();
		constantData.vertexBufferDescriptorIndex = renderData.m_TerrainData.TerrainVBView->GetIndex();
		constantData.indexBufferDescriptorIndex = renderData.m_TerrainData.TerrainIBView->GetIndex();
		constantData.indirectArgsBufferDescriptorIndex = renderData.m_TerrainData.TerrainIndirectArgsView->GetIndex();
		constantData.terrainMeshCountersBufferDescriptorIndex = renderData.m_TerrainData.

		ctx->BindLocalConstantBuffer(sizeof(TerrainClipmapGenConstantData), &constantData, 0);

		static constexpr uint32_t NUM_THREADS_CLIPMAP = 64;

		ctx->DispatchThreads(Vector3u(NUM_THREADS_CLIPMAP, NUM_THREADS_CLIPMAP, 1));

		//Add an extra pass to write the indirect args buffer for the terrain


		//Mark terrain BLAS for update, since the terrain vertices will be regenerated on the GPU, we need to update the BLAS with the new vertex buffer after that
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
		data.m_MaterialID = m_Terrain->m_TerrainMaterial->GatherMaterialData(renderData.m_MaterialDataBuffer); //TODO
		//Fill up instance data with RT specific info
		data.m_VertexBufferDescriptorIndex = m_Terrain->m_VertexBufferViews[m_Terrain->m_CurrentMesh]->GetIndex();
		data.m_VertexStride = m_Terrain->m_VertexLayout.GetStride();
		data.m_VertexPositionByteOffset = m_Terrain->m_VertexLayout.GetByteOffset(Render::VertexAttribute::TYPE_POSITION, 0);
		data.m_VertexNormalByteOffset = m_Terrain->m_VertexLayout.GetByteOffset(Render::VertexAttribute::TYPE_NORMAL, 0);
		data.m_VertexTangentByteOffset = m_Terrain->m_VertexLayout.GetByteOffset(Render::VertexAttribute::TYPE_TANGENT, 0);
		data.m_VertexUVByteOffset = m_Terrain->m_VertexLayout.GetByteOffset(Render::VertexAttribute::TYPE_UV, 0);
		data.m_IndexBufferDescriptorIndex = m_Terrain->m_IndexBufferViews[m_Terrain->m_CurrentMesh]->GetIndex();
		data.m_IndexStride = GetFormatBytesPerPixel(m_Terrain->m_IndexBuffers[m_Terrain->m_CurrentMesh]->GetDesc().m_Format);
		uint8_t* genericdata = (uint8_t*)&data;
		//Serialize instance data into byte buffer
		obj.m_InstanceDataIndex = renderData.m_InstanceData.size();
		renderData.m_InstanceData.insert(renderData.m_InstanceData.end(), genericdata, genericdata + sizeof(InstanceData));
		//======================================
		renderData.m_TotalInstanceCount++;
		obj.m_VB = m_Terrain->m_VertexBuffers[m_Terrain->m_CurrentMesh];
		obj.m_IB = m_Terrain->m_IndexBuffers[m_Terrain->m_CurrentMesh];
		obj.m_Topology = Render::PrimitiveTopology::PRIMITIVE_TOPOLOGY_TRIANGLELIST;
		obj.m_VertexLayout = m_Terrain->m_VertexLayout;
		obj.m_Material = m_Terrain->m_TerrainMaterial.get();
		renderData.m_VisibleMeshes.push_back(obj);

		Render::RaytracingInstanceDesc rtInstanceDesc = {};
		rtInstanceDesc.m_BLAS = m_Terrain->m_BLAS[m_Terrain->m_CurrentMesh];
		rtInstanceDesc.m_InstanceId = obj.m_InstanceDataIndex;
		rtInstanceDesc.m_Transform = data.m_Transform;
		rtInstanceDesc.m_HitGroupIndex = hitGroupLibrary.at(m_Terrain->m_TerrainMaterial->GetMaterial());
		renderData.m_RaytracingInstances.push_back(rtInstanceDesc);

		m_Terrain->m_CurrentMesh++;
	}

	void TerrainSceneObject::GatherMaterials(std::unordered_set<Material*>& outMaterials)
	{
		outMaterials.insert(m_Terrain->m_TerrainMaterial->GetMaterial());
	}

	void TerrainSceneObject::PrepareView(View* view)
	{
		//Do we even need this?
		//Feels like Terrain is almost equivalent to TerrainData. Should the terraincomponent have the ref to terrain when terrain contains mostly render side elements?
		ViewRenderData& prepareData = view->GetPrepareData();
		prepareData.m_TerrainData.TerrainHeightmap = m_Terrain->m_Heightmap;
		prepareData.m_TerrainData.TerrainVB = m_Terrain->m_VertexBuffers[m_Terrain->m_CurrentMesh];
		prepareData.m_TerrainData.TerrainIB = m_Terrain->m_IndexBuffers[m_Terrain->m_CurrentMesh];
		prepareData.m_TerrainData.TerrainIndirectArgsBuffer = m_Terrain->m_IndirectDrawArgumentBuffers[m_Terrain->m_CurrentMesh];
		prepareData.m_TerrainData.TerrainBLAS = m_Terrain->m_BLAS[m_Terrain->m_CurrentMesh];
		prepareData.m_TerrainData.TerrainPresent = true;
	}
}