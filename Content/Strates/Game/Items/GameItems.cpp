#include "GameItems.h"

#include "Tool.h"

namespace Strates
{
	namespace
	{
		struct Head { const char* Key; const char* Name; ToolGrade Grade; const char* Material; };

		// The materials of the tools, from the first.
		const Head kHeads[] = {
			{ "ocrelle", "d'ocrelle", { 1, 2.6f, 70, { 0.90f, 0.68f, 0.40f } }, "ocrelle" },
			{ "ferrane", "de ferrane", { 2, 4.2f, 240, { 0.80f, 0.72f, 0.70f } }, "plaque_ferrane" },
			{ "verdine", "de verdine", { 3, 6.5f, 700, { 0.34f, 0.80f, 0.60f } }, "plaque_verdine" },
		};
	}

	void RegisterGameItems(ItemRegistry& items)
	{
		items.Add<Material>("hampe", "Hampe", Material::Shape::Rod, glm::vec3(0.80f, 0.60f, 0.50f));
		items.Add<Material>("eclat_braisite", "Éclat de braisite", Material::Shape::Shard, glm::vec3(0.92f, 0.42f, 0.24f));
		items.Add<Material>("eclat_ferrane", "Éclat de ferrane", Material::Shape::Shard, glm::vec3(0.72f, 0.62f, 0.57f));
		items.Add<Material>("eclat_verdine", "Éclat de verdine", Material::Shape::Shard, glm::vec3(0.30f, 0.76f, 0.56f));
		items.Add<Material>("eclat_luminelle", "Éclat de luminelle", Material::Shape::Shard, glm::vec3(0.60f, 0.88f, 1.00f));
		items.Add<Material>("plaque_ferrane", "Plaque de ferrane", Material::Shape::Plate, glm::vec3(0.80f, 0.72f, 0.70f));
		items.Add<Material>("plaque_verdine", "Plaque de verdine", Material::Shape::Plate, glm::vec3(0.36f, 0.82f, 0.62f));
		for (const Head& head : kHeads)
		{
			const std::string key = head.Key, name = head.Name;
			items.Add<Burin>("burin_" + key, "Burin " + name, head.Grade);
			items.Add<Serpe>("serpe_" + key, "Serpe " + name, head.Grade);
			items.Add<Racloir>("racloir_" + key, "Racloir " + name, head.Grade);
		}
	}

	void RegisterGameRecipes(RecipeBook& book)
	{
		// ---- By hand ----
		book.Add(Station::Hand, "planches", 3, { { "lamellier", 1 } });
		book.Add(Station::Hand, "hampe", 3, { { "planches", 1 } });
		book.Add(Station::Hand, "hampe", 2, { { "flutier", 1 } });
		book.Add(Station::Hand, "presse", 1, { { "planches", 4 }, { "schiste", 2 }, { "planches", 1 } });

		// ---- At the press ----
		for (const Head& head : kHeads)
		{
			const std::string key = head.Key;
			book.Add(Station::Press, "burin_" + key, 1, { { "hampe", 2 }, { head.Material, 3 } });
			book.Add(Station::Press, "serpe_" + key, 1, { { "hampe", 1 }, { head.Material, 2 }, { "hampe", 1 } });
			book.Add(Station::Press, "racloir_" + key, 1, { { "hampe", 2 }, { head.Material, 1 }, { "lamelles", 2 } });
		}
		book.Add(Station::Press, "foyer", 1, { { "bleuargile", 2 }, { "schiste", 6 }, { "bleuargile", 2 } });
		book.Add(Station::Press, "appareil", 4, { { "schiste", 2 }, { "poudrelle", 1 }, { "schiste", 2 } });
		book.Add(Station::Press, "lampion", 2, { { "hampe", 1 }, { "bulbe", 1 }, { "lamelles", 1 } });
		book.Add(Station::Press, "lampion", 3, { { "hampe", 1 }, { "eclat_luminelle", 1 }, { "lamelles", 1 } });

		// ---- At the hearth: the shard of braisite under the pile burns ----
		book.Add(Station::Hearth, "plaque_ferrane", 1, { { "eclat_braisite", 1 }, { "eclat_ferrane", 2 } });
		book.Add(Station::Hearth, "plaque_verdine", 1, { { "eclat_braisite", 2 }, { "plaque_ferrane", 1 }, { "eclat_verdine", 2 } });
		book.Add(Station::Hearth, "vitrail", 4, { { "eclat_braisite", 1 }, { "poudrelle", 4 } });
	}
}
