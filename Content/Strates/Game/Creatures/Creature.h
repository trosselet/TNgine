#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <Game/Base/Noise.h>
#include <Game/Blocks/Block.h>
#include <Game/Player/Body.h>
#include <Game/Player/Vitals.h>
#include <Game/Render/BodyPart.h>
#include <Game/Render/TileSet.h>
#include <Game/Sound/Sounds.h>

namespace Strates
{
	class World;

	// What a creature knows of the world while it thinks.
	struct Senses
	{
		const World& Where;
		glm::vec3 Player{ 0.0f };     // its feet
		Vitals* Prey = nullptr;       // null: the player cannot be reached (flying)
		float Night = 0.0f;
		Random& Dice;
		std::vector<std::pair<std::string, glm::vec3>>* Calls = nullptr;   // others it wants to appear
		std::function<void(Sound, const glm::vec3&)> Heard;                // the noise it makes
	};

	// A living thing: a body, a will (Think) and a look (Build). Derive from it, or from Walker.
	class Creature
	{
	public:
		Creature(float vigour, float width, float height) : m_Vigour(vigour) { m_Body.Width = width; m_Body.Height = height; }
		virtual ~Creature() = default;

		void Update(Senses& senses, float dt);
		// A blow, pushing it away.
		virtual void Strike(float strength, const glm::vec3& from);
		virtual Drop Leaves(Random& dice) const = 0;
		// Adds its boxes, from its feet.
		virtual void Build(std::vector<BodyPart>& out) const = 0;

		Body& GetBody() { return m_Body; }
		const Body& GetBody() const { return m_Body; }
		// What is left of a great one, 0..1; under 0 for the others.
		virtual float Greatness() const { return -1.0f; }
		bool Alive() const { return m_Vigour > 0.0f; }
		float Yaw = 0.0f;

	protected:
		virtual void Think(Senses& senses, float dt) = 0;
		virtual float Gravity() const { return 24.0f; }
		virtual bool Ghostly() const { return false; }   // goes through everything

		// A box placed in the creature's own space: z forward, then turned with it.
		BodyPart Part(std::uint16_t tile, glm::vec3 center, glm::vec3 half, glm::vec3 color, glm::vec3 angles = glm::vec3(0.0f)) const;
		void TurnTo(float yaw, float speed, float dt);

		Body m_Body;
		float m_Vigour;
		float m_Age = 0.0f, m_Flash = 0.0f;   // m_Flash: just struck
		float m_Shoved = 0.0f;
	};

	// Goes about on the ground: strolls, climbs steps, runs from who struck it.
	class Walker : public Creature
	{
	public:
		using Creature::Creature;
		void Strike(float strength, const glm::vec3& from) override;

	protected:
		void Think(Senses& senses, float dt) override;
		void Go(const World& world, float yaw, float speed, float dt);
		float Stride() const { return m_Stride; }   // for the legs
		float m_Pace = 1.2f, m_Flight = 3.6f;

	private:
		float m_Goal = 0.0f, m_Until = 0.0f, m_Afraid = 0.0f, m_Stride = 0.0f;
		bool m_Strolling = false;
		glm::vec3 m_Danger{ 0.0f };
	};
}
