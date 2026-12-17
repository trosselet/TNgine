#include <doctest/doctest.h>

#include <cstring>
#include <fstream>

#include <nlohmann/json.hpp>

#include <Render/Assets/AssetFile.h>
#include <Render/Assets/AssetManager.h>
#include <Render/Model/GltfImporter.h>
#include <Render/Texture/Image.h>
#include <Render/Texture/TextureCompression.h>
#include <Scene/Components.h>
#include <Scene/ModelInstance.h>
#include <Scene/SceneSerializer.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include "TestHelpers.h"

using namespace TNgine;
using TNgine::Tests::Near;
using TNgine::Tests::TempDirectory;

namespace
{
	std::vector<uint8> EncodePng(const Image& image)
	{
		std::vector<uint8> png;
		stbi_write_png_to_func([](void* context, void* data, int size)
		{
			auto* out = static_cast<std::vector<uint8>*>(context);
			out->insert(out->end(), static_cast<uint8*>(data), static_cast<uint8*>(data) + size);
		}, &png, int(image.Width), int(image.Height), 4, image.Pixels.data(), int(image.Width * 4));
		return png;
	}

	std::string Base64(const std::vector<uint8>& data)
	{
		static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		std::string out;
		for (size_t i = 0; i < data.size(); i += 3)
		{
			const uint32 n = (uint32(data[i]) << 16) | (i + 1 < data.size() ? uint32(data[i + 1]) << 8 : 0) | (i + 2 < data.size() ? data[i + 2] : 0);
			out += table[(n >> 18) & 63];
			out += table[(n >> 12) & 63];
			out += i + 1 < data.size() ? table[(n >> 6) & 63] : '=';
			out += i + 2 < data.size() ? table[n & 63] : '=';
		}
		return out;
	}

	void WriteFile(const std::filesystem::path& path, const void* data, size_t size)
	{
		std::ofstream file(path, std::ios::binary);
		file.write(static_cast<const char*>(data), std::streamsize(size));
	}

	template<typename T>
	void Append(std::vector<uint8>& buffer, const std::vector<T>& values)
	{
		const size_t offset = buffer.size();
		buffer.resize(offset + values.size() * sizeof(T));
		std::memcpy(buffer.data() + offset, values.data(), values.size() * sizeof(T));
	}

	// A small glTF: a quad (u16 indices, normals, UVs) and a triangle without normals or indices.
	//   nodes: Root (translated, rotated) -> Quad (mesh 0) ; Root -> Pair (matrix, mesh 1 with 2 primitives)
	struct TestGltf
	{
		nlohmann::json Json;
		std::vector<uint8> Buffer;
	};

	TestGltf MakeTestGltf()
	{
		TestGltf g;
		const std::vector<float> quadPositions = { -1, 0, -1,   1, 0, -1,   1, 0, 1,   -1, 0, 1 };
		const std::vector<float> quadNormals = { 0, 1, 0,   0, 1, 0,   0, 1, 0,   0, 1, 0 };
		const std::vector<float> quadUVs = { 0, 0,   1, 0,   1, 1,   0, 1 };
		const std::vector<uint16_t> quadIndices = { 0, 2, 1,   0, 3, 2 };
		const std::vector<float> triangle = { 0, 0, 0,   1, 0, 0,   0, 1, 0 };   // normal +Z

		Append(g.Buffer, quadPositions);   // 0..47
		Append(g.Buffer, quadNormals);     // 48..95
		Append(g.Buffer, quadUVs);         // 96..127
		Append(g.Buffer, quadIndices);     // 128..139
		g.Buffer.resize(140);              // 4-byte alignment for the floats after
		Append(g.Buffer, triangle);        // 140..175

		using nlohmann::json;
		g.Json = {
			{ "asset", { { "version", "2.0" } } },
			{ "scene", 0 },
			{ "scenes", json::array({ { { "nodes", { 0 } } } }) },
			{ "nodes", json::array({
				{ { "name", "Root" }, { "children", { 1, 2 } }, { "translation", { 1, 2, 3 } }, { "rotation", { 0, 0.7071068, 0, 0.7071068 } } },
				{ { "name", "Quad" }, { "mesh", 0 }, { "scale", { 2, 2, 2 } } },
				{ { "name", "Pair" }, { "mesh", 1 }, { "matrix", { 1,0,0,0, 0,1,0,0, 0,0,1,0, 5,6,7,1 } } } }) },
			{ "meshes", json::array({
				{ { "name", "QuadMesh" }, { "primitives", json::array({ { { "attributes", { { "POSITION", 0 }, { "NORMAL", 1 }, { "TEXCOORD_0", 2 } } }, { "indices", 3 }, { "material", 0 } } }) } },
				{ { "name", "Triangles" }, { "primitives", json::array({
					{ { "attributes", { { "POSITION", 4 } } }, { "material", 1 } },
					{ { "attributes", { { "POSITION", 4 } } } } }) } } }) },
			{ "materials", json::array({
				{ { "name", "Textured" }, { "pbrMetallicRoughness", { { "baseColorTexture", { { "index", 0 } } } } } },
				{ { "name", "Red" }, { "pbrMetallicRoughness", { { "baseColorFactor", { 1.0, 0.0, 0.0, 0.5 } } } } } }) },
			{ "accessors", json::array({
				{ { "bufferView", 0 }, { "componentType", 5126 }, { "count", 4 }, { "type", "VEC3" }, { "min", { -1, 0, -1 } }, { "max", { 1, 0, 1 } } },
				{ { "bufferView", 1 }, { "componentType", 5126 }, { "count", 4 }, { "type", "VEC3" } },
				{ { "bufferView", 2 }, { "componentType", 5126 }, { "count", 4 }, { "type", "VEC2" } },
				{ { "bufferView", 3 }, { "componentType", 5123 }, { "count", 6 }, { "type", "SCALAR" } },
				{ { "bufferView", 4 }, { "componentType", 5126 }, { "count", 3 }, { "type", "VEC3" }, { "min", { 0, 0, 0 } }, { "max", { 1, 1, 0 } } } }) },
			{ "bufferViews", json::array({
				{ { "buffer", 0 }, { "byteOffset", 0 }, { "byteLength", 48 } },
				{ { "buffer", 0 }, { "byteOffset", 48 }, { "byteLength", 48 } },
				{ { "buffer", 0 }, { "byteOffset", 96 }, { "byteLength", 32 } },
				{ { "buffer", 0 }, { "byteOffset", 128 }, { "byteLength", 12 } },
				{ { "buffer", 0 }, { "byteOffset", 140 }, { "byteLength", 36 } } }) },
			{ "textures", json::array({ { { "source", 0 } } }) },
		};
		return g;
	}

	Image Checker()
	{
		Image image = Image::Solid(4, 2, 255, 0, 0);
		for (size_t i = 0; i < 4; ++i) image.Pixels[(4 + i) * 4 + 2] = 255;   // second row: magenta
		return image;
	}

	// Writes model.gltf (+ external model.bin and checker.png) in `dir`; returns its path.
	std::string WriteTextGltf(const std::filesystem::path& dir)
	{
		TestGltf g = MakeTestGltf();
		WriteFile(dir / "model.bin", g.Buffer.data(), g.Buffer.size());
		const std::vector<uint8> png = EncodePng(Checker());
		std::filesystem::create_directories(dir / "textures");
		WriteFile(dir / "textures" / "checker.png", png.data(), png.size());

		g.Json["buffers"] = nlohmann::json::array({ { { "uri", "model.bin" }, { "byteLength", g.Buffer.size() } } });
		g.Json["images"] = nlohmann::json::array({ { { "uri", "textures/checker.png" } } });
		const std::string text = g.Json.dump(1);
		WriteFile(dir / "model.gltf", text.data(), text.size());
		return (dir / "model.gltf").generic_string();
	}
}

TEST_SUITE("Assets")
{
	TEST_CASE("Asset paths: directory and join")
	{
		CHECK(AssetDirectory("Models://Table/table.gltf") == "Models://Table");
		CHECK(AssetDirectory("Models://table.gltf") == "Models://");
		CHECK(AssetDirectory("C:/data/model.glb") == "C:/data");
		CHECK(AssetDirectory("model.glb").empty());

		CHECK(AssetJoin("Models://Table", "wood.png") == "Models://Table/wood.png");
		CHECK(AssetJoin("Models://", "wood.png") == "Models://wood.png");
		CHECK(AssetJoin("Models://Table", "../Shared/./wood.png") == "Models://Shared/wood.png");
		CHECK(AssetJoin("C:\\data\\models", "tex\\a.png") == "C:/data/models/tex/a.png");
		CHECK(AssetJoin("/home/me", "a.png") == "/home/me/a.png");
		CHECK(AssetJoin("Models://Table", "Textures://wood.png") == "Textures://wood.png");   // already absolute
		CHECK(AssetJoin("", "wood.png") == "wood.png");
	}

	TEST_CASE("Asset listing and extensions")
	{
		TempDirectory dir;
		std::filesystem::create_directories(dir.Path / "sub");
		for (const char* name : { "a.gltf", "sub/b.GLB", "notes.txt", "sub/c.png" })
		{
			WriteFile(dir.Path / name, "x", 1);
		}
		const std::string root = dir.Path.generic_string();

		const std::vector<std::string> models = ListAssetFiles(root, [](std::string_view path) { return AssetManager::IsModelFile(path); });
		CHECK(models == std::vector<std::string>{ root + "/a.gltf", root + "/sub/b.GLB" });
		CHECK(ListAssetFiles(root).size() == 4);
		CHECK(ListAssetFiles(root + "/missing").empty());

		std::vector<std::string> folders, files;
		REQUIRE(ListAssetFolder(root, folders, files));
		CHECK(folders == std::vector<std::string>{ root + "/sub" });
		CHECK(files == std::vector<std::string>{ root + "/a.gltf", root + "/notes.txt" });   // not recursive
		REQUIRE(ListAssetFolder(root + "/sub", folders, files));
		CHECK(folders.empty());
		CHECK(files.size() == 2);
		CHECK_FALSE(ListAssetFolder(root + "/missing", folders, files));

		CHECK(AssetExtension("Models://Table/Table.GLTF") == ".gltf");
		CHECK(AssetExtension("Models://a.b/file") == "");
		CHECK(AssetExtension("noext") == "");
	}

	TEST_CASE("Image decode (PNG) and failure")
	{
		const Image source = Checker();
		const std::vector<uint8> png = EncodePng(source);

		Image decoded;
		REQUIRE(ImageLoader::Decode(png.data(), png.size(), decoded));
		CHECK(decoded.Width == 4);
		CHECK(decoded.Height == 2);
		CHECK(decoded.Pixels == source.Pixels);

		std::string error;
		const char junk[] = "definitely not an image";
		CHECK_FALSE(ImageLoader::Decode(junk, sizeof(junk), decoded, &error));
		CHECK_FALSE(error.empty());
		CHECK_FALSE(decoded.IsValid());
		CHECK_FALSE(ImageLoader::Decode(nullptr, 0, decoded));

		TempDirectory dir;
		WriteFile(dir.Path / "c.png", png.data(), png.size());
		CHECK(ImageLoader::Load((dir.Path / "c.png").generic_string(), decoded));
		CHECK(decoded.Width == 4);
		CHECK_FALSE(ImageLoader::Load((dir.Path / "missing.png").generic_string(), decoded, &error));
		CHECK(error.find("missing.png") != std::string::npos);
	}

	TEST_CASE("BC7: solid colours exact, pictures close, alpha kept, odd sizes; noise is refused")
	{
		using namespace TextureCompression;
		const Image solid = Image::Solid(8, 8, 200, 31, 77);
		CHECK(Psnr(solid, DecompressBC7(CompressBC7(solid), 8, 8)) > 45.0f);
		for (uint8 alpha : { uint8(255), uint8(0) })
		{
			const Image flat = Image::Solid(4, 4, 255, 255, 255, alpha);
			CHECK(std::abs(int(DecompressBC7(CompressBC7(flat), 4, 4).Pixels[3]) - int(alpha)) <= (alpha == 255 ? 0 : 1));   // (the last bit is shared with the colours)
		}

		// A smooth picture with an edge, of a size that is not a multiple of 4.
		Image picture;
		picture.Width = 250;
		picture.Height = 131;
		picture.Pixels.resize(size_t(picture.Width) * picture.Height * 4);
		for (uint32 y = 0; y < picture.Height; ++y)
		{
			for (uint32 x = 0; x < picture.Width; ++x)
			{
				uint8* p = &picture.Pixels[(size_t(y) * picture.Width + x) * 4];
				const bool right = x > 120;
				p[0] = static_cast<uint8>(right ? 220 - y / 2 : 40 + x);
				p[1] = static_cast<uint8>(right ? 180 : 90 + y);
				p[2] = static_cast<uint8>(60 + (x + y) / 4);
				p[3] = static_cast<uint8>(255 - y);
			}
		}
		const std::vector<uint8> blocks = CompressBC7(picture);
		CHECK(blocks.size() == size_t(63) * 33 * 16);
		CHECK(Psnr(picture, DecompressBC7(blocks, picture.Width, picture.Height)) > 40.0f);
		const Baked baked = Bake(picture, true);
		CHECK(baked.Compressed);
		CHECK(baked.Levels.size() == ImageLoader::MipCount(250, 131));
		CHECK(baked.Levels.back().size() == 16);

		// Every pixel another colour: four colours on one line cannot show it.
		Image noise = picture;
		uint32 seed = 1;
		for (uint8& value : noise.Pixels) { seed = seed * 1664525u + 1013904223u; value = static_cast<uint8>(seed >> 24); }
		const Baked kept = Bake(noise, true);
		CHECK_FALSE(kept.Compressed);
		CHECK(kept.Levels.front() == noise.Pixels);

		// Kept on disk by content; a damaged file is not used.
		TempDirectory directory;
		SetCacheDirectory(directory.Path);
		const uint64 key = Hash(picture.Pixels.data(), picture.Pixels.size());
		Baked loaded;
		CHECK_FALSE(LoadCached(key, loaded));
		SaveCached(key, baked);
		REQUIRE(LoadCached(key, loaded));
		CHECK(loaded.Compressed);
		CHECK(loaded.Width == 250);
		CHECK(loaded.Levels == baked.Levels);
		for (const auto& file : std::filesystem::directory_iterator(directory.Path)) std::filesystem::resize_file(file.path(), 1000);
		CHECK_FALSE(LoadCached(key, loaded));
		SetCacheDirectory({});
	}

	TEST_CASE("Mip chain: count and filtering")
	{
		CHECK(ImageLoader::MipCount(1, 1) == 1);
		CHECK(ImageLoader::MipCount(256, 256) == 9);
		CHECK(ImageLoader::MipCount(256, 64) == 9);
		CHECK(ImageLoader::MipCount(5, 3) == 3);   // 5x3, 2x1, 1x1

		// Half black, half white.
		Image image = Image::Solid(2, 2, 0, 0, 0, 0);
		for (int i = 0; i < 2; ++i) { for (int c = 0; c < 4; ++c) image.Pixels[size_t(i) * 4 + size_t(c)] = 255; }

		const Image linear = ImageLoader::Downsample(image, false);
		REQUIRE(linear.IsValid());
		CHECK(linear.Width == 1);
		CHECK(linear.Pixels[0] == 128);

		// sRGB: averaged as light (linear 0.5 = sRGB 188), alpha stays linear.
		const Image srgb = ImageLoader::Downsample(image, true);
		CHECK(srgb.Pixels[0] == 188);
		CHECK(srgb.Pixels[3] == 128);

		// Odd sizes shrink without reading out of bounds.
		const Image odd = ImageLoader::Downsample(Image::Solid(3, 1, 10, 20, 30), true);
		CHECK(odd.Width == 1);
		CHECK(odd.Height == 1);
		CHECK(odd.Pixels[1] == 20);
	}

	TEST_CASE("glTF import: hierarchy, transforms, geometry, materials, external files")
	{
		TempDirectory dir;
		const std::string path = WriteTextGltf(dir.Path);

		ModelData model;
		std::string error, warnings;
		REQUIRE_MESSAGE(GltfImporter::Import(path, model, &error, &warnings), error);

		// Nodes: parents first.
		REQUIRE(model.Nodes.size() == 3);
		CHECK(model.Nodes[0].Name == "Root");
		CHECK(model.Nodes[0].Parent == -1);
		CHECK(Near(model.Nodes[0].Position, { 1, 2, 3 }));
		CHECK(Near(model.Nodes[0].Rotation * glm::vec3(1, 0, 0), { 0, 0, -1 }, 1e-4f));   // 90 deg around Y
		CHECK(model.Nodes[1].Name == "Quad");
		CHECK(model.Nodes[1].Parent == 0);
		CHECK(Near(model.Nodes[1].Scale, { 2, 2, 2 }));
		CHECK(model.Nodes[1].Mesh == 0);
		CHECK(Near(model.Nodes[2].Position, { 5, 6, 7 }));   // from the matrix
		CHECK(model.Nodes[2].Mesh == 1);

		// Geometry.
		REQUIRE(model.Meshes.size() == 2);
		const MeshData& quad = model.Meshes[0].Primitives.at(0).Geometry;
		CHECK(quad.Vertices.size() == 4);
		CHECK(quad.Indices == std::vector<uint32>{ 0, 2, 1, 0, 3, 2 });
		CHECK(Near(quad.Vertices[2].Position, { 1, 0, 1 }));
		CHECK(quad.Vertices[2].UV == glm::vec2(1, 1));

		REQUIRE(model.Meshes[1].Primitives.size() == 2);
		const MeshData& triangle = model.Meshes[1].Primitives[0].Geometry;
		CHECK(triangle.Indices == std::vector<uint32>{ 0, 1, 2 });          // generated
		CHECK(Near(triangle.Vertices[0].Normal, { 0, 0, 1 }));             // computed
		CHECK(model.Meshes[1].Primitives[0].Material == 1);
		CHECK(model.Meshes[1].Primitives[1].Material == -1);

		// Materials and images.
		REQUIRE(model.Materials.size() == 2);
		CHECK(model.Materials[0].BaseColorImage == 0);
		CHECK(model.Materials[1].BaseColorImage == -1);
		CHECK(model.Materials[1].BaseColor == glm::vec4(1, 0, 0, 0.5f));
		REQUIRE(model.Images.size() == 1);
		CHECK(model.Images[0].Pixels.Pixels == Checker().Pixels);
		CHECK(model.Images[0].SourcePath == (dir.Path / "textures" / "checker.png").generic_string());
	}

	TEST_CASE("glTF import: PBR material channels")
	{
		TempDirectory dir;
		TestGltf g = MakeTestGltf();
		WriteFile(dir.Path / "model.bin", g.Buffer.data(), g.Buffer.size());
		const std::vector<uint8> png = EncodePng(Checker());
		WriteFile(dir.Path / "checker.png", png.data(), png.size());
		g.Json["buffers"] = nlohmann::json::array({ { { "uri", "model.bin" }, { "byteLength", g.Buffer.size() } } });
		g.Json["images"] = nlohmann::json::array({ { { "uri", "checker.png" } } });
		g.Json["materials"][0] = {
			{ "name", "Full" },
			{ "pbrMetallicRoughness", { { "baseColorTexture", { { "index", 0 } } }, { "metallicRoughnessTexture", { { "index", 0 } } },
				{ "metallicFactor", 0.25 }, { "roughnessFactor", 0.75 } } },
			{ "normalTexture", { { "index", 0 }, { "scale", 0.5 } } },
			{ "occlusionTexture", { { "index", 0 }, { "strength", 0.3 } } },
			{ "emissiveTexture", { { "index", 0 } } },
			{ "emissiveFactor", { 1.0, 0.5, 0.0 } },
			{ "extensions", { { "KHR_materials_emissive_strength", { { "emissiveStrength", 4.0 } } } } },
			{ "alphaMode", "MASK" },
			{ "alphaCutoff", 0.3 },
			{ "doubleSided", true },
		};
		const std::string text = g.Json.dump(1);
		WriteFile(dir.Path / "model.gltf", text.data(), text.size());
		const std::string path = (dir.Path / "model.gltf").generic_string();

		ModelData model;
		std::string error;
		REQUIRE_MESSAGE(GltfImporter::Import(path, model, &error), error);
		REQUIRE(model.Materials.size() == 2);
		const ModelMaterial& full = model.Materials[0];
		CHECK(full.BaseColorImage == 0);
		CHECK(full.MetallicRoughnessImage == 0);
		CHECK(full.NormalImage == 0);
		CHECK(full.OcclusionImage == 0);
		CHECK(full.EmissiveImage == 0);
		CHECK(Near(full.Metallic, 0.25f));
		CHECK(Near(full.Roughness, 0.75f));
		CHECK(Near(full.NormalScale, 0.5f));
		CHECK(Near(full.OcclusionStrength, 0.3f));
		CHECK(Near(full.Emissive, { 4.0f, 2.0f, 0.0f }));   // factor x strength
		CHECK(full.AlphaMode == "MASK");
		CHECK(Near(full.AlphaCutoff, 0.3f));
		CHECK(full.DoubleSided);

		// glTF defaults when a material leaves them out.
		const ModelMaterial& red = model.Materials[1];
		CHECK(red.Metallic == 1.0f);
		CHECK(red.Roughness == 1.0f);
		CHECK(red.NormalImage == -1);
		CHECK(red.Emissive == glm::vec3(0.0f));
		CHECK(red.AlphaMode == "OPAQUE");
		CHECK_FALSE(red.DoubleSided);

		// Converted for the engine: sRGB emissive colour <= 1 and a strength.
		AssetManager assets(nullptr);
		Ref<Model> loaded = assets.LoadModel(path);
		REQUIRE(loaded);
		const MaterialParams& material = loaded->Meshes[0][0].Material;
		CHECK(Near(material.Metallic, 0.25f));
		CHECK(Near(material.Roughness, 0.75f));
		CHECK(Near(material.EmissiveStrength, 4.0f));
		CHECK(Near(material.Emissive, { 1.0f, 0.7354f, 0.0f }, 1e-3f));
		CHECK(material.Alpha == AlphaMode::Mask);
		CHECK(Near(material.AlphaCutoff, 0.3f));
		CHECK(material.DoubleSided);

		// No material: engine defaults, not glTF ones.
		const MaterialParams& none = loaded->Meshes[1][1].Material;
		CHECK(none.Metallic == 0.0f);
		CHECK(none.EmissiveStrength == 1.0f);
	}

	TEST_CASE("Texture names: colour and linear data maps")
	{
		CHECK(AssetManager::LinearName("Textures://n.png") == "Textures://n.png?linear");
		CHECK(AssetManager::LinearName("Textures://n.png?linear") == "Textures://n.png?linear");
		CHECK(AssetManager::IsLinearName("Models://a.gltf#image0?linear"));
		CHECK_FALSE(AssetManager::IsLinearName("Textures://n.png"));
		CHECK(AssetManager::StripLinear("Textures://n.png?linear") == "Textures://n.png");
		CHECK(AssetManager::StripLinear("Textures://n.png") == "Textures://n.png");

		// The slots tell which kind each map needs.
		for (const MaterialTextureSlot& slot : kMaterialTextureSlots)
		{
			const bool colour = slot.Member == &MaterialParams::Texture || slot.Member == &MaterialParams::EmissiveMap;
			CHECK(slot.SRGB == colour);
		}
	}

	TEST_CASE("Scene save/load keeps the PBR parameters")
	{
		Scene scene;
		auto& renderer = scene.CreateEntity("Ball").AddComponent<MeshRendererComponent>();
		renderer.Metallic = 0.9f;
		renderer.Roughness = 0.15f;
		renderer.NormalScale = 2.0f;
		renderer.OcclusionStrength = 0.4f;
		renderer.Emissive = { 0.1f, 0.2f, 0.3f };
		renderer.EmissiveStrength = 5.0f;
		renderer.Alpha = AlphaMode::Mask;
		renderer.AlphaCutoff = 0.25f;
		renderer.DoubleSided = true;
		auto& glass = scene.CreateEntity("Glass").AddComponent<MeshRendererComponent>();
		glass.Alpha = AlphaMode::Blend;

		const SceneSerializer::Json saved = SceneSerializer::Save(scene, {});
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, saved, {}));
		const auto& ball = loaded.FindEntityByName("Ball").GetComponent<MeshRendererComponent>();
		CHECK(Near(ball.Metallic, 0.9f));
		CHECK(Near(ball.Roughness, 0.15f));
		CHECK(Near(ball.NormalScale, 2.0f));
		CHECK(Near(ball.OcclusionStrength, 0.4f));
		CHECK(Near(ball.Emissive, { 0.1f, 0.2f, 0.3f }));
		CHECK(Near(ball.EmissiveStrength, 5.0f));
		CHECK(ball.Alpha == AlphaMode::Mask);
		CHECK(Near(ball.AlphaCutoff, 0.25f));
		CHECK(ball.DoubleSided);
		const auto& pane = loaded.FindEntityByName("Glass").GetComponent<MeshRendererComponent>();
		CHECK(pane.Alpha == AlphaMode::Blend);
		CHECK_FALSE(pane.DoubleSided);

		// Older scenes without these keys get the defaults.
		SceneSerializer::Json old = saved;
		for (auto& entity : old["entities"])
		{
			auto& mesh = entity["components"]["MeshRenderer"];
			for (const char* key : { "metallic", "roughness", "normalScale", "occlusionStrength", "emissive", "emissiveStrength" }) mesh.erase(key);
		}
		REQUIRE(SceneSerializer::Load(loaded, old, {}));
		const auto& legacy = loaded.FindEntityByName("Ball").GetComponent<MeshRendererComponent>();
		CHECK(legacy.Roughness == MaterialParams().Roughness);
		CHECK(legacy.EmissiveStrength == 1.0f);
		CHECK(legacy.Alpha == AlphaMode::Mask);   // kept: only the keys above were removed

		CHECK(AlphaModeFromString("blend") == AlphaMode::Blend);
		CHECK(AlphaModeFromString("BLEND") == AlphaMode::Blend);
		CHECK(AlphaModeFromString("") == AlphaMode::Opaque);
		CHECK(std::string(ToString(AlphaMode::Mask)) == "mask");
	}

	TEST_CASE("glTF import: binary .glb with embedded buffer and image")
	{
		TestGltf g = MakeTestGltf();
		const std::vector<uint8> png = EncodePng(Checker());
		const size_t imageOffset = g.Buffer.size();
		g.Buffer.insert(g.Buffer.end(), png.begin(), png.end());
		while (g.Buffer.size() % 4) g.Buffer.push_back(0);

		g.Json["bufferViews"].push_back({ { "buffer", 0 }, { "byteOffset", imageOffset }, { "byteLength", png.size() } });
		g.Json["images"] = nlohmann::json::array({ { { "bufferView", 5 }, { "mimeType", "image/png" } } });
		g.Json["buffers"] = nlohmann::json::array({ { { "byteLength", g.Buffer.size() } } });

		std::string json = g.Json.dump();
		while (json.size() % 4) json += ' ';

		// GLB: header, JSON chunk, BIN chunk.
		std::vector<uint8> glb;
		auto u32 = [&](uint32 v) { Append(glb, std::vector<uint32>{ v }); };
		u32(0x46546C67); u32(2); u32(uint32(12 + 8 + json.size() + 8 + g.Buffer.size()));
		u32(uint32(json.size())); u32(0x4E4F534A); glb.insert(glb.end(), json.begin(), json.end());
		u32(uint32(g.Buffer.size())); u32(0x004E4942); glb.insert(glb.end(), g.Buffer.begin(), g.Buffer.end());

		TempDirectory dir;
		WriteFile(dir.Path / "model.glb", glb.data(), glb.size());

		ModelData model;
		std::string error;
		REQUIRE_MESSAGE(GltfImporter::Import((dir.Path / "model.glb").generic_string(), model, &error), error);
		CHECK(model.Nodes.size() == 3);
		CHECK(model.Meshes.at(0).Primitives.at(0).Geometry.Indices.size() == 6);
		REQUIRE(model.Images.size() == 1);
		CHECK(model.Images[0].SourcePath.empty());   // embedded
		CHECK(model.Images[0].Pixels.Pixels == Checker().Pixels);
	}

	TEST_CASE("glTF import: errors are reported, not thrown")
	{
		TempDirectory dir;
		ModelData model;
		std::string error;

		CHECK_FALSE(GltfImporter::Import((dir.Path / "missing.gltf").generic_string(), model, &error));
		CHECK(error.find("missing.gltf") != std::string::npos);

		const std::string broken = "{ \"asset\": { \"version\": \"2.0\" }, \"nodes\": [ ";
		WriteFile(dir.Path / "broken.gltf", broken.data(), broken.size());
		CHECK_FALSE(GltfImporter::Import((dir.Path / "broken.gltf").generic_string(), model, &error));

		// Valid file whose buffer is missing.
		TestGltf g = MakeTestGltf();
		g.Json["buffers"] = nlohmann::json::array({ { { "uri", "nowhere.bin" }, { "byteLength", g.Buffer.size() } } });
		const std::string text = g.Json.dump();
		WriteFile(dir.Path / "nobuffer.gltf", text.data(), text.size());
		CHECK_FALSE(GltfImporter::Import((dir.Path / "nobuffer.gltf").generic_string(), model, &error));
	}

	TEST_CASE("AssetLibrary: load on demand, reverse lookup, sorted names")
	{
		AssetLibrary<int> library;
		int loads = 0;
		library.SetLoader([&](std::string_view name) -> Ref<int>
		{
			++loads;
			return name == "seven" ? std::make_shared<int>(7) : nullptr;
		});

		auto seven = library.Get("seven");
		REQUIRE(seven);
		CHECK(*seven == 7);
		CHECK(library.Get("seven") == seven);   // cached: loaded once
		CHECK(loads == 1);
		CHECK(library.FindName(seven) == "seven");
		CHECK_FALSE(library.Get("unknown"));
		CHECK_FALSE(library.Contains("unknown"));

		library.Register("b", std::make_shared<int>(2));
		library.Register("a", std::make_shared<int>(1));
		CHECK(library.GetNames() == std::vector<std::string>{ "a", "b", "seven" });
	}

	TEST_CASE("AssetManager + InstantiateModel + scene save/load")
	{
		TempDirectory dir;
		const std::string path = WriteTextGltf(dir.Path);

		Scene scene;
		std::string saved;
		{
			AssetManager assets(nullptr);   // CPU only
			Ref<Model> model = assets.LoadModel(path);
			REQUIRE(model);
			CHECK(assets.LoadModel(path) == model);   // cached
			CHECK(assets.GetMeshes().Contains(AssetManager::MeshName(path, 0, 0)));
			CHECK(assets.GetMeshes().Contains(AssetManager::MeshName(path, 1, 1)));
			CHECK_FALSE(assets.LoadModel((dir.Path / "nope.gltf").generic_string()));

			// Colour: glTF factors are linear, components hold sRGB.
			const Model::Part& red = model->Meshes[1][0];
			CHECK(Near(red.Material.Color.r, 1.0f));
			CHECK(Near(red.Material.Color.a, 0.5f));

			Entity root = InstantiateModel(scene, *model);
			CHECK(root.GetName() == "model");
			REQUIRE(root.GetChildren().size() == 1);
			Entity rootNode = scene.Wrap(root.GetChildren()[0]);
			CHECK(rootNode.GetName() == "Root");
			CHECK(Near(scene.GetWorldPosition(rootNode), { 1, 2, 3 }));

			Entity quad = scene.FindEntityByName("Quad");
			REQUIRE(quad);
			CHECK(quad.GetComponent<MeshRendererComponent>().MeshAsset == assets.GetMeshes().Get(AssetManager::MeshName(path, 0, 0)));
			CHECK(Near(quad.GetTransform().Scale, { 2, 2, 2 }));

			// Two primitives: two child entities, the node itself has no renderer.
			Entity pair = scene.FindEntityByName("Pair");
			REQUIRE(pair);
			CHECK_FALSE(pair.HasComponent<MeshRendererComponent>());
			CHECK(pair.GetChildren().size() == 2);
			CHECK(scene.FindEntityByName("Pair [1]").HasComponent<MeshRendererComponent>());

			SceneSerializerContext context;
			context.Meshes = &assets.GetMeshes();
			context.Textures = &assets.GetTextures();
			saved = SceneSerializer::Save(scene, context).dump();
		}

		// A fresh asset manager: the scene loads the model it needs by itself.
		AssetManager fresh(nullptr);
		SceneSerializerContext context;
		context.Meshes = &fresh.GetMeshes();
		context.Textures = &fresh.GetTextures();
		Scene loaded;
		REQUIRE(SceneSerializer::Load(loaded, SceneSerializer::Json::parse(saved), context));
		CHECK(fresh.GetLoadedModels() == std::vector<std::string>{ path });

		Entity quad = loaded.FindEntityByName("Quad");
		REQUIRE(quad);
		CHECK(quad.GetComponent<MeshRendererComponent>().MeshAsset == fresh.GetMeshes().Get(AssetManager::MeshName(path, 0, 0)));
		CHECK(loaded.FindEntityByName("Pair [0]").GetComponent<MeshRendererComponent>().MeshAsset != nullptr);
	}
}
