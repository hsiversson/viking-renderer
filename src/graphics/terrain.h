#pragma once

#include "Core/memory.h"
#include "Graphics/SceneObject.h"

using namespace vkr;

namespace vkr::Render
{
	class Buffer;
	class PipelineState;
	class Shader;
	class Texture;
};

namespace vkr::Graphics
{
	class MaterialInstance;
	class View;

	class Terrain
	{
	public:
		static constexpr uint32_t GRID_RESOLUTION = 256; //Vertices per side
		static constexpr float CELL_SIZE = 4.0f; //Meters between vertices
		static constexpr float HEIGHTMAP_WORLD_SIZE = 2048.0f;

		bool Init();

		float m_HeightScale = 100.0f; //Multiplier applied to the normalized heightmap
		float m_HeightOffset = 0.0f; //World space Y offset

		Ref<Render::Texture> m_Heightmap;
		Ref<Render::TextureView> m_HeightmapView;
		Ref<MaterialInstance> m_TerrainMaterial;
		//Vertices are written by a compute shader every frame, topology is fixed
		//Double buffered so a frame never writes vertices/BLAS still in use by the previous frame
		static constexpr uint32_t NUM_BUFFERS = 2;
		Ref<Render::Buffer> m_VertexBuffer[NUM_BUFFERS];
		Ref<Render::Buffer> m_IndexBuffer;
		Ref<Render::BLAS> m_BLAS[NUM_BUFFERS];
		Ref<Render::BufferView> m_VertexBufferView[NUM_BUFFERS]; //Raw read view
		Ref<Render::BufferView> m_VertexBufferRWView[NUM_BUFFERS]; //Raw read-write view for the compute shader
		Ref<Render::BufferView> m_IndexBufferView;
		Render::VertexLayout m_VertexLayout;
	};

	class TerrainSceneObject : public PrimitiveSceneObject
	{
	public:
		TerrainSceneObject(Ref<Terrain> terrain);
		virtual void CollectRenderObjects(ViewRenderData& renderdata, const std::unordered_map<Material*, uint32_t>& hitGroupLibrary) override;
		virtual void GatherMaterials(std::unordered_set<Material*>& outMaterials) override;

		void PrepareView(View* view);

	private:
		Ref<Terrain> m_Terrain;
	};

	class TerrainRenderer
	{
	public:
		TerrainRenderer() = default;
		~TerrainRenderer() = default;

		bool Init();

		void GenerateClipmapMesh(View* view);

	private:
		Ref<Render::Shader> m_ClipmapMeshCS;
		Ref<Render::PipelineState> m_ClipmapMeshPSO;
	};
};