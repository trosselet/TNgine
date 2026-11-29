#ifndef SCENE_HISTORY_H__INCLUDED
#define SCENE_HISTORY_H__INCLUDED

#include <deque>
#include <utility>

#include "SceneSerializer.h"

namespace TNgine
{
	// Undo / redo for editors, built on whole-scene snapshots (SceneSerializer::Save):
	// no per-operation command code, every kind of edit (inspector, duplicate, delete,
	// component add / remove, custom components) is covered automatically.
	//
	//   history.Reset(SceneSerializer::Save(scene, ctx));          // after load / new scene
	//   if (idle) history.Capture(SceneSerializer::Save(scene, ctx));  // records a step when it changed
	//   if (history.Undo(snapshot)) SceneSerializer::Load(scene, snapshot, ctx);
	//
	// Capture when an edit is finished (mouse released, text field left), so one drag is one step.
	class SceneHistory
	{
	public:
		using Json = SceneSerializer::Json;

		explicit SceneHistory(size_t maxSteps = 100) : m_MaxSteps(maxSteps) {}

		// Forget everything; `current` becomes the base state.
		void Reset(Json current)
		{
			m_Undo.clear();
			m_Redo.clear();
			m_Current = std::move(current);
		}

		// Records a step if `current` differs from the last known state. Returns true if recorded.
		bool Capture(Json current)
		{
			if (current == m_Current)
			{
				return false;
			}

			m_Undo.push_back(std::move(m_Current));
			if (m_Undo.size() > m_MaxSteps)
			{
				m_Undo.pop_front();
			}
			m_Redo.clear();
			m_Current = std::move(current);
			return true;
		}

		// Moves one step back / forward; `out` receives the state to load.
		bool Undo(Json& out) { return Step(m_Undo, m_Redo, out); }
		bool Redo(Json& out) { return Step(m_Redo, m_Undo, out); }

		bool CanUndo() const { return !m_Undo.empty(); }
		bool CanRedo() const { return !m_Redo.empty(); }
		size_t GetUndoCount() const { return m_Undo.size(); }
		size_t GetRedoCount() const { return m_Redo.size(); }

		const Json& GetCurrent() const { return m_Current; }
		// The state `steps` back in the undo stack (1 = the previous one), null when out of range.
		const Json* PeekUndo(size_t steps) const { return steps >= 1 && steps <= m_Undo.size() ? &m_Undo[m_Undo.size() - steps] : nullptr; }

		// What changed between two scene snapshots, in a few words ("Edit Player", "Create Cube",
		// "Delete 2 entities", "Environment"...), for undo history lists.
		static std::string Describe(const Json& before, const Json& after)
		{
			const Json empty = Json::array();
			const Json& a = before.contains("entities") ? before["entities"] : empty;
			const Json& b = after.contains("entities") ? after["entities"] : empty;
			auto name = [](const Json& e) { return e.value("name", std::string("Entity")); };
			auto find = [](const Json& list, const Json& id) -> const Json*
			{
				for (const Json& e : list) if (e.contains("id") && e["id"] == id) return &e;
				return nullptr;
			};
			if (b.size() > a.size())
			{
				const size_t added = b.size() - a.size();
				for (const Json& e : b) if (e.contains("id") && !find(a, e["id"])) return added == 1 ? "Create " + name(e) : "Create " + name(e) + " (+" + std::to_string(added - 1) + ")";
				return "Create " + std::to_string(added) + " entities";
			}
			if (b.size() < a.size())
			{
				const size_t removed = a.size() - b.size();
				for (const Json& e : a) if (e.contains("id") && !find(b, e["id"])) return removed == 1 ? "Delete " + name(e) : "Delete " + name(e) + " (+" + std::to_string(removed - 1) + ")";
				return "Delete " + std::to_string(removed) + " entities";
			}
			size_t changed = 0;
			std::string first;
			for (const Json& e : b)
			{
				const Json* old = e.contains("id") ? find(a, e["id"]) : nullptr;
				if (old && *old != e)
				{
					if (changed++ == 0)
					{
						if (old->value("name", std::string()) != e.value("name", std::string())) first = "Rename " + name(*old) + " to " + name(e);
						else if (old->value("parent", Json()) != e.value("parent", Json())) first = "Re-parent " + name(e);
						else first = "Edit " + name(e);
					}
				}
			}
			if (changed == 1) return first;
			if (changed > 1) return first + " (+" + std::to_string(changed - 1) + ")";
			if (before.value("environment", Json()) != after.value("environment", Json())) return "Environment";
			return "Edit scene";
		}

	private:
		bool Step(std::deque<Json>& from, std::deque<Json>& to, Json& out)
		{
			if (from.empty())
			{
				return false;
			}
			to.push_back(std::move(m_Current));
			m_Current = std::move(from.back());
			from.pop_back();
			out = m_Current;
			return true;
		}

	private:
		std::deque<Json> m_Undo;
		std::deque<Json> m_Redo;
		Json m_Current;
		size_t m_MaxSteps;
	};
}

#endif // !SCENE_HISTORY_H__INCLUDED
