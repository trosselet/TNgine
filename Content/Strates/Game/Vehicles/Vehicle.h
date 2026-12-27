#pragma once

#include <memory>
#include <string>
#include <vector>

#include <Game/Player/Body.h>
#include <Game/Render/BodyPart.h>

namespace Strates
{
	class World;

	struct VehicleTiles { std::uint16_t Wood = 0, Metal = 0, Plain = 0; };

	// What whoever sits in it asks for.
	struct Steering
	{
		glm::vec2 Walk{ 0.0f };                    // x: right, y: forward
		glm::vec3 Looks{ 0.0f, 0.0f, -1.0f };      // level
	};

	// Something one sits in. Kept in the world, and in the bag as an item of the same key.
	class Vehicle
	{
	public:
		explicit Vehicle(std::string key) : m_Key(std::move(key)) {}
		virtual ~Vehicle() = default;

		const std::string& Key() const { return m_Key; }
		Body& GetBody() { return m_Body; }
		const Body& GetBody() const { return m_Body; }
		float Yaw = 0.0f;                          // like the player's

		// `driver`: null when nobody sits in it. Gives back how much it turned whoever sits there.
		virtual float Update(const World& world, const Steering* driver, float dt) = 0;
		virtual float Seat() const { return 0.1f; }   // over its position, for the feet
		virtual void Nudge(const glm::vec3& push) { m_Body.Velocity += push; }   // someone walks into it
		virtual void Build(const VehicleTiles& tiles, std::vector<BodyPart>& out) const = 0;

		static std::unique_ptr<Vehicle> Make(const std::string& key);   // null: not a vehicle

	protected:
		glm::vec3 Ahead() const;
		// A part given as if it looked to -Z, turned with it (and leaning by `pitch`).
		BodyPart Part(std::uint16_t tile, const glm::vec3& at, const glm::vec3& half, const glm::vec3& color, float pitch = 0.0f) const;
		Body m_Body;

	private:
		std::string m_Key;
	};

	// Floats, and is rowed. It slides far on ice, and hardly moves on dry ground.
	class Boat final : public Vehicle
	{
	public:
		explicit Boat(std::string key);
		float Update(const World& world, const Steering* driver, float dt) override;
		void Build(const VehicleTiles& tiles, std::vector<BodyPart>& out) const override;

	private:
		float m_Stroke = 0.0f, m_Turning = 0.0f;
	};

	// Runs on rails: down by itself, up with a push, faster on Power Rails.
	class Cart final : public Vehicle
	{
	public:
		static constexpr float kPushed = 8.0f, kFastest = 15.0f;
		explicit Cart(std::string key);
		float Update(const World& world, const Steering* driver, float dt) override;
		void Nudge(const glm::vec3& push) override;
		void Build(const VehicleTiles& tiles, std::vector<BodyPart>& out) const override;
		float Speed() const { return m_Speed; }

	private:
		struct Point { glm::vec3 At, Way; };       // Way: where the track goes there, 1 long
		void Settle(const World& world, const glm::ivec3& cell);
		int Choose(const World& world, const glm::vec3* looks) const;   // the side to leave by; -1: none
		void TurnBack();
		glm::vec3 Edge(const World& world, int side) const;             // from the middle of the cell to there
		float Length(const World& world) const { return glm::length(Edge(world, m_From)) + glm::length(Edge(world, m_To)); }
		Point Where(const World& world) const;

		bool m_OnRail = false;
		glm::ivec3 m_Cell{ 0 };
		int m_From = -1, m_To = -1;                // sides of the cell; -1: its middle
		float m_Along = 0.0f, m_Speed = 0.0f;      // from m_From to m_To
		float m_Pitch = 0.0f;
	};
}
