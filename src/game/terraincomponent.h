#pragma once
#include "component.h"
#include "core/types.h"
#include "graphics/terrain.h"

namespace vkr::Game
{
	struct TerrainComponent : public IComponent
	{
		std::filesystem::path m_HeightmapFilePath;
		Ref<Graphics::Terrain> m_Terrain;

		PROPERTY(editable, min = 1, max = 10, default = 1)
			int m_ClipmapLevels = 1;

		PROPERTY(editable, min = 0.0, step = 1.0, default = 100.0)
			float m_HeightScale = 100.0f;

		PROPERTY(editable, step = 1.0, default = 0.0)
			float m_HeightOffset = 0.0f;

	};
}