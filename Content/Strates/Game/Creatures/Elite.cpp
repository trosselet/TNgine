#include "Elite.h"

namespace Strates
{
	const std::vector<EliteTrait>& EliteTraits()
	{
		static const std::vector<EliteTrait> all = {
			{ .Key = "vif", .Name = "Swift", .Color = { 1.0f, 0.92f, 0.40f }, .Haste = 1.45f, .Relic = "relique_vif" },
			{ .Key = "rage", .Name = "Raging", .Color = { 1.0f, 0.36f, 0.26f }, .Haste = 1.1f, .Harm = 1.6f, .Size = 1.25f, .Relic = "relique_rage" },
			{ .Key = "geant", .Name = "Giant", .Color = { 0.80f, 0.62f, 0.44f }, .Vigour = 5.0f, .Haste = 0.85f, .Harm = 1.3f, .Size = 1.55f, .Relic = "relique_geant" },
			{ .Key = "gele", .Name = "Frozen", .Color = { 0.56f, 0.86f, 1.0f }, .Vigour = 3.0f, .Chills = 16.0f, .Relic = "relique_gele" },
			{ .Key = "avide", .Name = "Draining", .Color = { 0.80f, 0.40f, 0.86f }, .Drinks = 0.20f, .Relic = "relique_avide" },
			{ .Key = "double", .Name = "Splitting", .Color = { 0.50f, 0.94f, 0.60f }, .Vigour = 2.0f, .Splits = 2, .Relic = "relique_double" },
		};
		return all;
	}
}
