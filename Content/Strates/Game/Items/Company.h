#pragma once

#include "Tool.h"

namespace Strates
{
	// Put on a friend: it bites harder.
	class Collar final : public Material
	{
	public:
		Collar(std::string key, std::string name, int grade, glm::vec3 color) : Material(std::move(key), std::move(name), Shape::Plate, color), m_Grade(grade), m_Tint(color) {}
		int Grade() const { return m_Grade; }
		int MaxStack() const override { return 5; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;

	private:
		int m_Grade;
		glm::vec3 m_Tint;
	};

	// Brings every friend back, wherever it was left.
	class Whistle final : public Item
	{
	public:
		using Item::Item;
		int MaxStack() const override { return 1; }
		Sound UseSound() const override { return Sound::Note; }
		bool Repeats() const override { return false; }
		bool Use(UseContext& context) const override { context.Whistles = true; context.Pause = 1.0f; return false; }
		std::vector<Pixel> Picture(const TileSet& tiles, int size) const override;
	};
}
