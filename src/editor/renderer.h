#pragma once

#if ENABLE_EDITOR
namespace vkr::Render
{
	class PipelineState;
	class TextureView;
	class RenderTaskEvent;
	class RenderTargetView;
}

struct ImDrawList;
struct ImDrawData;
struct ImTextureData;
namespace vkr::Editor
{
	class Renderer
	{
	public:
		Renderer();
		~Renderer();

		bool Init();

		void Render();

	private:
		void RenderTask(const uint32_t renderDataIndex);
		void UpdateTextures(ImDrawData* drawData);
		void DestroyTexture(ImTextureData* texture);

	private:
		Ref<Render::PipelineState> m_SdrShader;
		Ref<Render::PipelineState> m_HdrShader;

		struct RetiredTexture
		{
			Ref<Render::TextureView> m_View;
			uint64_t m_RetireFrame;
		};
		std::vector<RetiredTexture> m_RetiredTextures;
		std::unordered_map<Render::TextureView*, Ref<Render::TextureView>> m_TextureViews;
		uint64_t m_FrameIndex = 0;

		struct ImGuiVertex
		{
			Vector2f pos;
			Vector2f uv;
			uint32_t col;
		};

		struct RenderData
		{
			std::vector<ImDrawList*> m_DrawLists;
			Vector2f m_ViewportOffset;
			Vector2f m_ViewportSize;
			Vector2f m_ViewportScale;
			Ref<Render::RenderTaskEvent> m_Event;

			RenderData() {}
			~RenderData() { Clear(); }
			void Clear();
		};
		std::array<RenderData, 3> m_RenderData;
		uint32_t m_CurrentRenderDataIndex;
	};
}
#endif //ENABLE_EDITOR
