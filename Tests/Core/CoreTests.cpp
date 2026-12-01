#include <set>
#include <string>

#include <doctest/doctest.h>

#include <Core/Logging/LogHistory.h>
#include <Core/Utils/Utils.hpp>

#include <Core/Containers/DynArray.hpp>
#include <Core/Containers/HashMap.hpp>
#include <Core/UUID/UUID.h>
#include <Core/Utils/Profiler.h>

using namespace TNgine;

TEST_SUITE("Core")
{
	TEST_CASE("UUID: random ids are unique, explicit ids round-trip")
	{
		std::set<uint64> seen;
		for (int i = 0; i < 1000; ++i)
		{
			seen.insert(Core::UUID().GetID());
		}
		CHECK(seen.size() == 1000);

		const Core::UUID fixed(42);
		CHECK(fixed.GetID() == 42);
		CHECK(static_cast<uint64>(fixed) == 42);
		CHECK(fixed == Core::UUID(42));
		CHECK(fixed != Core::UUID(43));
	}

	TEST_CASE("DynArray: push, access, grow")
	{
		DynArray<int> array;
		CHECK(array.Empty());

		for (int i = 0; i < 100; ++i)
		{
			array.PushBack(i);
		}
		CHECK(array.Size() == 100);
		CHECK(array.Capacity() >= 100);
		CHECK(array.Front() == 0);
		CHECK(array.Back() == 99);
		CHECK(array.At(50) == 50);

		int sum = 0;
		for (int value : array) sum += value;
		CHECK(sum == 4950);
	}

	TEST_CASE("DynArray: insert, erase, find, remove")
	{
		DynArray<int> array;
		array.Assign({ 1, 2, 3, 4, 5 });

		array.Insert(1, 10);   // 1 10 2 3 4 5
		CHECK(array.Size() == 6);
		CHECK(array.At(1) == 10);
		CHECK(array.At(2) == 2);

		array.Erase(0);        // 10 2 3 4 5
		CHECK(array.Front() == 10);

		array.Erase(1, 3);     // [1, 3) removed: 10 4 5
		CHECK(array.Size() == 3);
		CHECK(array.At(1) == 4);

		CHECK(array.Find(5) == 2);
		CHECK(array.Find(99) == -1);
		CHECK(array.Contains(4));

		CHECK(array.Remove(4));
		CHECK_FALSE(array.Remove(4));
		CHECK(array.Size() == 2);

		array.Assign({ 7, 1, 7, 7, 2 });
		array.RemoveAll(7);
		CHECK(array.Size() == 2);
		CHECK(array.At(0) == 1);
		CHECK(array.At(1) == 2);

		CHECK(array.PopBack() == 2);
		CHECK(array.Size() == 1);
		array.Clear();
		CHECK(array.Empty());
	}

	TEST_CASE("DynArray: resize keeps values, move leaves source empty")
	{
		DynArray<std::string> array;
		array.PushBack("a");
		array.PushBack("b");
		array.Resize(4);
		CHECK(array.Size() == 4);
		CHECK(array.At(1) == "b");
		CHECK(array.At(3).empty());

		DynArray<std::string> moved(std::move(array));
		CHECK(moved.Size() == 4);
		CHECK(moved.At(0) == "a");
	}

	TEST_CASE("HashMap: insert, find, overwrite, remove, rehash")
	{
		HashMap<std::string, int> map;
		map.Insert("one", 1);
		map.Insert("two", 2);
		CHECK(map.Size() == 2);
		REQUIRE(map.Find("one") != nullptr);
		CHECK(*map.Find("one") == 1);
		CHECK(map.Find("three") == nullptr);

		map.Insert("one", 11);   // same key: replaces
		CHECK(map.Size() == 2);
		CHECK(*map.Find("one") == 11);

		CHECK(map.Remove("two"));
		CHECK_FALSE(map.Remove("two"));
		CHECK_FALSE(map.Contains("two"));

		for (int i = 0; i < 500; ++i)
		{
			map.Insert("key" + std::to_string(i), i);
		}
		CHECK(map.Size() == 501);
		map.Rehash(1024);
		CHECK(map.BucketCount() >= 1024);
		for (int i = 0; i < 500; ++i)
		{
			const int* value = map.Find("key" + std::to_string(i));
			REQUIRE(value != nullptr);
			CHECK(*value == i);
		}
	}
}

TEST_CASE("LogHistory: engine messages are kept for in-app consoles")
{
	using namespace TNgine::Core;
	LogHistory& history = LogHistory::Instance();
	history.Clear();
	const uint64_t before = history.GetTotal();

	CLOG_INFO("[Test] hello {}", 42);
	CLOG_WARN("[Test] careful");
	CLOG_ERROR("[Test] broken");

	std::vector<LogEntry> lines;
	history.Snapshot(lines);
	REQUIRE(lines.size() >= 3);
	CHECK(lines[lines.size() - 3].Message == "[Test] hello 42");
	CHECK(lines[lines.size() - 3].Level == LogLevel::Info);
	CHECK(lines.back().Level == LogLevel::Error);
	CHECK(lines.back().Time.size() == 8);   // HH:MM:SS
	CHECK(history.GetCount(LogLevel::Warning) == 1);
	CHECK(history.GetCount(LogLevel::Error) == 1);
	CHECK(history.GetTotal() == before + 3);

	// Bounded: old messages go away.
	const size_t capacity = history.Capacity;
	history.Capacity = 5;
	for (int i = 0; i < 20; ++i) history.Add(LogLevel::Info, "00:00:00", "line " + std::to_string(i));
	history.Snapshot(lines);
	CHECK(lines.size() == 5);
	CHECK(lines.back().Message == "line 19");
	history.Capacity = capacity;
	history.Clear();
	history.Snapshot(lines);
	CHECK(lines.empty());
}

TEST_SUITE("Core")
{
	TEST_CASE("Profiler: sections per frame, history, summary, pause")
	{
		using TNgine::Profiler;
		Profiler& profiler = Profiler::Get();
		profiler.Clear();
		profiler.SetPaused(false);
		for (int i = 0; i < 300; ++i)
		{
			profiler.BeginFrame();
			profiler.Record("Test physics", 2.0f);
			profiler.Record("Test physics", 1.0f);           // twice in a frame: added
			std::string scripts = "Test scripts";            // another pointer, same name: one section
			profiler.Record(scripts.c_str(), static_cast<float>(i % 2));
			{ TNGINE_PROFILE("Test scope"); }
			profiler.EndFrame();
		}
		CHECK(profiler.GetFrameCount() == Profiler::kHistory);   // the oldest ones dropped
		const auto summary = profiler.Summarize();
		REQUIRE(summary.size() >= 4);
		CHECK(summary[0].Name == "Frame");
		auto find = [&](const char* name) -> const Profiler::Summary*
		{
			for (const auto& s : summary) if (s.Name == name) return &s;
			return nullptr;
		};
		REQUIRE(find("Test physics"));
		CHECK(find("Test physics")->Average == doctest::Approx(3.0f));
		CHECK(find("Test physics")->Last == doctest::Approx(3.0f));
		REQUIRE(find("Test scripts"));
		CHECK(find("Test scripts")->Max == doctest::Approx(1.0f));
		CHECK(find("Test scripts")->Average == doctest::Approx(0.5f));
		CHECK(find("Test scripts")->Last == doctest::Approx(1.0f));   // frame 299: odd
		REQUIRE(find("Test scope"));
		CHECK(find("Test scope")->Average >= 0.0f);

		// Paused: frames are not kept.
		profiler.SetPaused(true);
		profiler.BeginFrame();
		profiler.Record("Test physics", 50.0f);
		profiler.EndFrame();
		for (const auto& s : profiler.Summarize())
		{
			if (s.Name == "Test physics") CHECK(s.Max == doctest::Approx(3.0f));   // the paused frame was not kept
		}
		profiler.SetPaused(false);
		profiler.Clear();
		CHECK(profiler.GetFrameCount() == 0);
	}
}
