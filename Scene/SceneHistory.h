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
