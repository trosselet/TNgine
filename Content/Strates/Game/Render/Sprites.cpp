#include "Sprites.h"

#include <algorithm>
#include <array>
#include <map>
#include <stdexcept>
#include <string>

namespace Strates::Sprites
{
	namespace
	{
		using glm::vec3;

		struct Drawing { const char* Name; const char* Rows; };

		// 1 2 3 4: the matter, from the light to the shade; p q r s: the second colour, the same way; a b c: wood;
		// w x: cloth and cord; g h: glass; u v: water; l m: leaf; e f: stone; y z: gold; o n: embers; k: a hole.
		const Drawing kDrawings[] = {
#include "Sprites.inl"
		};

		// Things that have a drawing of their own. A colour under 0: the one of the thing.
		struct Own { const char* Item; const char* Drawing; vec3 Color{ -1.0f }, Trim{ -1.0f }; };
		const Own kOwn[] = {
			{ "eclat_braisite", "coal", { 0.36f, 0.30f, 0.38f }, { 1.0f, 0.56f, 0.26f } },
			{ "eclat_ferrane", "nugget" }, { "eclat_verdine", "nugget" }, { "eclat_aurine", "nugget" }, { "eclat_cobalt", "nugget" },
			{ "eclat_luminelle", "crystal" }, { "eclat_creux", "crystal" }, { "eclat_couronne", "crystal" },
			{ "eclat_sel", "powder" }, { "sel_trempe", "powder" }, { "poussiere_etoile", "powder" },
			{ "coeur_strate", "heart" }, { "echo", "echo" }, { "os", "bone" }, { "ambre", "amber" }, { "corde", "rope" }, { "plume", "feather" }, { "soie_pli", "cloth" }, { "fourrure_givre", "fur" }, { "toison", "fur" },
			{ "nasse", "fish trap", { 0.86f, 0.66f, 0.40f } }, { "ecaille_braise", "scale" }, { "dent_mer", "tooth" }, { "nageoire", "fin" }, { "perle", "pearl" }, { "cle_donjon", "key" },
			{ "terminal_poche", "tablet", { 0.44f, 0.38f, 0.52f }, { 0.76f, 0.64f, 1.0f } },
			{ "fiole", "bottle", { 0.80f, 0.90f, 0.96f } },
			{ "noyau_elite", "core" }, { "noyau_ardent", "core" }, { "noyau_geode", "core" }, { "coeur_four", "core" }, { "voix_creuse", "core" },

			{ "epi_thermelle", "grain", { 0.98f, 0.72f, 0.36f } }, { "gousse_perlune", "bean" }, { "racine_rouge", "root" }, { "courge_fruit", "gourd" },
			{ "piment_feu", "pepper" }, { "baie_givre", "berries" }, { "galette", "bread", { 0.90f, 0.60f, 0.36f } }, { "feuillet", "fillet" }, { "feuillete", "fillet", { 0.78f, 0.48f, 0.28f } },
			{ "nectar", "drop" }, { "infusion", "tea" }, { "soupe_spore", "bowl" }, { "spore_douce", "mushroom" }, { "chapeau_grille", "mushroom", { 0.74f, 0.54f, 0.42f } }, { "rouleau_algue", "roll" },
			{ "raie_schiste", "flatfish" }, { "corallin", "fish" }, { "givrelle", "fish" }, { "aveugline", "fish" }, { "voilefin", "sailfish" }, { "anguille", "eel" },
			{ "filet_grille", "cookedfish" }, { "poisson_sale", "cookedfish" },
			{ "brochette", "skewer" }, { "tarte_baies", "pie" }, { "tourte", "pie" }, { "festin", "feast" },

			{ "thermelle", "seeds", { 0.96f, 0.72f, 0.38f } }, { "perlune", "seeds", { 0.70f, 0.64f, 0.96f } }, { "racine", "seeds", { 0.90f, 0.38f, 0.42f } },
			{ "courge", "seeds", { 0.98f, 0.84f, 0.50f } }, { "piment", "seeds", { 1.0f, 0.50f, 0.26f } }, { "baie", "seeds", { 0.48f, 0.60f, 1.0f } },

			{ "cloche", "bell", { 0.56f, 0.50f, 0.70f }, { 0.62f, 0.92f, 1.0f } }, { "cloche_haute", "bell", { 0.84f, 0.76f, 1.0f }, { 1.0f, 0.86f, 0.50f } },
			{ "cloche_aveugle", "bell", { 0.26f, 0.42f, 0.52f }, { 0.52f, 0.90f, 0.92f } }, { "cloche_ardente", "bell", { 0.40f, 0.30f, 0.36f }, { 1.0f, 0.50f, 0.22f } },
			{ "cloche_four", "bell", { 0.30f, 0.46f, 0.94f }, { 1.0f, 0.66f, 0.32f } }, { "cloche_creuse", "bell", { 0.58f, 0.74f, 1.0f }, { 0.80f, 0.68f, 1.0f } },
			{ "cloche_etoile", "bell", { 0.44f, 0.52f, 0.86f }, { 1.0f, 0.90f, 0.56f } }, { "tambour", "drum", { 0.84f, 0.36f, 0.32f }, { 0.90f, 0.70f, 0.42f } },

			{ "palmes", "flippers" }, { "masque", "mask" }, { "collier_perles", "pearls" }, { "medaille_hameau", "medal" }, { "lentille", "lens" }, { "ruban", "ribbon" },
			{ "charme_etoile", "star" }, { "crampon", "hook" }, { "coque_geode", "shell" }, { "poumon_nacre", "shell" }, { "oeil_donjon", "eye" },
		};

		vec3 Towards(const vec3& from, const vec3& to, float much) { return glm::mix(from, to, much); }

		// Steps of one colour: the light is warm, the shade goes to violet, as on the blocks.
		std::array<vec3, 4> Steps(const vec3& color)
		{
			return { Towards(color, vec3(1.0f, 0.97f, 0.86f), 0.42f), color, Towards(color * 0.76f, vec3(0.34f, 0.22f, 0.40f), 0.14f), Towards(color * 0.54f, vec3(0.28f, 0.17f, 0.34f), 0.24f) };
		}

		// x < 0: nothing there.
		vec3 ColorOf(char letter, const std::array<vec3, 4>& own, const std::array<vec3, 4>& trim)
		{
			if (letter >= '1' && letter <= '4') return own[std::size_t(letter - '1')];
			if (letter >= 'p' && letter <= 's') return trim[std::size_t(letter - 'p')];
			switch (letter)
			{
			case '.': return vec3(-1.0f);
			case 'a': return { 0.82f, 0.60f, 0.42f };
			case 'b': return { 0.66f, 0.44f, 0.34f };
			case 'c': return { 0.48f, 0.30f, 0.29f };
			case 'w': return { 0.98f, 0.93f, 0.82f };
			case 'x': return { 0.80f, 0.70f, 0.64f };
			case 'g': return { 0.90f, 0.97f, 1.0f };
			case 'h': return { 0.62f, 0.74f, 0.84f };
			case 'u': return { 0.46f, 0.82f, 0.84f };
			case 'v': return { 0.28f, 0.58f, 0.68f };
			case 'l': return { 0.42f, 0.78f, 0.56f };
			case 'm': return { 0.22f, 0.52f, 0.46f };
			case 'e': return { 0.60f, 0.54f, 0.68f };
			case 'f': return { 0.42f, 0.36f, 0.50f };
			case 'y': return { 1.0f, 0.82f, 0.44f };
			case 'z': return { 0.80f, 0.54f, 0.32f };
			case 'o': return { 1.0f, 0.60f, 0.28f };
			case 'n': return { 0.84f, 0.30f, 0.28f };
			case 'k': return { 0.24f, 0.17f, 0.27f };
			default: throw std::runtime_error(std::string("no colour is called ") + letter);
			}
		}

		using Cells = std::array<char, std::size_t(kGrid * kGrid)>;

		// In the middle of the grid, with room for the line around.
		Cells Placed(const Drawing& drawing)
		{
			std::vector<std::string> rows(1);
			for (const char* at = drawing.Rows; *at; ++at)
			{
				if (*at == '/') rows.emplace_back();
				else rows.back() += *at;
			}
			std::size_t wide = 0;
			for (const std::string& row : rows) wide = std::max(wide, row.size());
			if (wide > std::size_t(kGrid - 2) || rows.size() > std::size_t(kGrid - 2)) throw std::runtime_error(std::string("too large a drawing: ") + drawing.Name);
			Cells cells;
			cells.fill('.');
			const std::size_t left = (std::size_t(kGrid) - wide) / 2, top = (std::size_t(kGrid) - rows.size()) / 2;
			for (std::size_t y = 0; y < rows.size(); ++y) for (std::size_t x = 0; x < rows[y].size(); ++x) cells[(top + y) * kGrid + left + x] = rows[y][x];
			return cells;
		}

		const std::map<std::string_view, Cells>& Table()
		{
			static const std::map<std::string_view, Cells> table = []
			{
				std::map<std::string_view, Cells> all;
				for (const Drawing& drawing : kDrawings) all.emplace(drawing.Name, Placed(drawing));
				return all;
			}();
			return table;
		}

		const Own* OwnOf(std::string_view item)
		{
			const auto at = std::find_if(std::begin(kOwn), std::end(kOwn), [&](const Own& own) { return item == own.Item; });
			return at == std::end(kOwn) ? nullptr : at;
		}
	}

	std::vector<Pixel> Draw(std::string_view drawing, const glm::vec3& color, const glm::vec3& trim, int size)
	{
		const auto found = Table().find(drawing);
		if (found == Table().end()) throw std::runtime_error("no drawing is called " + std::string(drawing));
		const Cells& cells = found->second;
		const std::array<vec3, 4> own = Steps(color), second = Steps(trim);
		const auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= kGrid || y >= kGrid ? '.' : cells[std::size_t(y * kGrid + x)]; };

		std::array<Pixel, std::size_t(kGrid * kGrid)> small{};
		for (int y = 0; y < kGrid; ++y)
			for (int x = 0; x < kGrid; ++x)
			{
				vec3 c = ColorOf(at(x, y), own, second);
				if (c.x < 0.0f)
				{
					// The line around: the darkest of what it touches. ItemModel leaves it out by how dark it is.
					for (const glm::ivec2 step : { glm::ivec2(0, -1), glm::ivec2(-1, 0), glm::ivec2(1, 0), glm::ivec2(0, 1) })
						if (const char beside = at(x + step.x, y + step.y); beside != '.') { c = Towards(vec3(0.10f, 0.06f, 0.12f), ColorOf(beside, own, second), 0.05f); break; }
					if (c.x < 0.0f) { small[std::size_t(y * kGrid + x)] = { 0, 0, 0, 0 }; continue; }
				}
				c = glm::clamp(c, 0.0f, 1.0f) * 255.0f + 0.5f;
				small[std::size_t(y * kGrid + x)] = { std::uint8_t(c.r), std::uint8_t(c.g), std::uint8_t(c.b), 255 };
			}
		std::vector<Pixel> out(std::size_t(size) * std::size_t(size));
		for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) out[std::size_t(y) * std::size_t(size) + std::size_t(x)] = small[std::size_t(y * kGrid / size * kGrid + x * kGrid / size)];
		return out;
	}

	std::vector<Pixel> DrawFor(std::string_view item, std::string_view otherwise, const glm::vec3& color, int size)
	{
		const Own* own = OwnOf(item);
		if (!own) return Draw(otherwise, color, size);
		const vec3 main = own->Color.x < 0.0f ? color : own->Color;
		return Draw(own->Drawing, main, own->Trim.x < 0.0f ? main : own->Trim, size);
	}

	bool HasOwn(std::string_view item) { return OwnOf(item) != nullptr; }

	std::vector<Pixel> Shadow(std::string_view drawing, int size)
	{
		std::vector<Pixel> out = Draw(drawing, vec3(0.8f), size);
		// The line around it a little stronger than the inside.
		for (Pixel& pixel : out) if (pixel.A) pixel = { 112, 76, 58, std::uint8_t(int(pixel.R) + pixel.G + pixel.B < 330 ? 150 : 95) };
		return out;
	}

	std::vector<std::string_view> All()
	{
		std::vector<std::string_view> names;
		for (const Drawing& drawing : kDrawings) names.push_back(drawing.Name);
		return names;
	}
}
