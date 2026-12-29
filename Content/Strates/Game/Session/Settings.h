#pragma once

#include <string>

namespace Strates
{
	// What each one likes, whatever the world: kept in one file beside the worlds.
	struct Settings
	{
		int ViewDistance = 5;        // columns
		float FieldOfView = 68.0f;   // degrees, upwards
		float MouseSpeed = 1.0f;
		float Volume = 0.8f;
		bool TurnedMouse = false;    // pushing the mouse away looks down
		bool FullScreen = false;
		bool WaitsForScreen = true;  // no more frames than the screen shows
		bool ShowsFps = false;
		bool NamesBlocks = true;     // what one looks at, at the top
		bool GivesTips = true;
		bool ShowsMap = true;        // the small one, in the corner

		static constexpr int kNearest = 3, kFarthest = 10;

		std::string Write() const;
		// What is missing keeps its usual value, what is out of bounds is brought back in.
		static Settings Read(const std::string& text);
		void Save(const std::string& path) const;
		static Settings Load(const std::string& path);
		bool operator==(const Settings&) const = default;
	};
}
