#include "GltfImporter.h"

#include <algorithm>
#include <cstring>
#include <functional>

#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include <Render/Assets/AssetFile.h>

// tinygltf: our nlohmann/json, no stb (images are decoded by ImageLoader), no writer.
#include <nlohmann/json.hpp>
#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#define TINYGLTF_IMPLEMENTATION
#define TINYGLTF_NO_INCLUDE_JSON
#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_NO_EXTERNAL_IMAGE_WRITE
#include <tiny_gltf.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

using namespace TNgine;

namespace
{
	bool ReadNumber(const tinygltf::Accessor& accessor, const unsigned char* p, float& value)
	{
		switch (accessor.componentType)
		{
		case TINYGLTF_COMPONENT_TYPE_FLOAT:          std::memcpy(&value, p, 4); return true;
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:  value = accessor.normalized ? *p / 255.0f : float(*p); return true;
		case TINYGLTF_COMPONENT_TYPE_BYTE:           { int8_t v; std::memcpy(&v, p, 1); value = accessor.normalized ? std::max(v / 127.0f, -1.0f) : float(v); return true; }
		case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: { uint16_t v; std::memcpy(&v, p, 2); value = accessor.normalized ? v / 65535.0f : float(v); return true; }
		case TINYGLTF_COMPONENT_TYPE_SHORT:          { int16_t v; std::memcpy(&v, p, 2); value = accessor.normalized ? std::max(v / 32767.0f, -1.0f) : float(v); return true; }
		default: return false;
		}
	}

	// A sparse accessor's few values over the others (morph targets: the vertices that move).
	bool ReadSparse(const tinygltf::Model& model, const tinygltf::Accessor& accessor, int components, std::vector<float>& out)
	{
		if (!accessor.sparse.isSparse) return true;
		auto bytes = [&](int viewIndex, size_t offset, size_t size) -> const unsigned char*
		{
			if (viewIndex < 0 || viewIndex >= int(model.bufferViews.size())) return nullptr;
			const tinygltf::BufferView& view = model.bufferViews[size_t(viewIndex)];
			if (view.buffer < 0 || view.buffer >= int(model.buffers.size())) return nullptr;
			const auto& data = model.buffers[size_t(view.buffer)].data;
			return view.byteOffset + offset + size <= data.size() ? data.data() + view.byteOffset + offset : nullptr;
		};
		const size_t count = size_t(accessor.sparse.count);
		const size_t indexSize = size_t(std::max(tinygltf::GetComponentSizeInBytes(uint32_t(accessor.sparse.indices.componentType)), 0));
		const size_t valueSize = size_t(std::max(tinygltf::GetComponentSizeInBytes(uint32_t(accessor.componentType)), 0));
		if (indexSize == 0 || indexSize > 4 || valueSize == 0) return false;
		const unsigned char* indices = bytes(accessor.sparse.indices.bufferView, size_t(accessor.sparse.indices.byteOffset), count * indexSize);
		const unsigned char* values = bytes(accessor.sparse.values.bufferView, size_t(accessor.sparse.values.byteOffset), count * valueSize * size_t(components));
		if (!indices || !values) return false;
		for (size_t i = 0; i < count; ++i)
		{
			uint32 index = 0;
			std::memcpy(&index, indices + i * indexSize, indexSize);   // (little endian)
			if (index >= accessor.count) return false;
			for (size_t c = 0; c < size_t(components); ++c)
			{
				if (!ReadNumber(accessor, values + (i * size_t(components) + c) * valueSize, out[index * size_t(components) + c])) return false;
			}
		}
		return true;
	}

	// Reads an accessor as floats (components per element), converting normalized integers.
	bool ReadFloats(const tinygltf::Model& model, int accessorIndex, int components, std::vector<float>& out)
	{
		if (accessorIndex < 0 || accessorIndex >= int(model.accessors.size())) return false;
		const tinygltf::Accessor& accessor = model.accessors[size_t(accessorIndex)];
		if (tinygltf::GetNumComponentsInType(uint32_t(accessor.type)) != components) return false;

		out.assign(accessor.count * size_t(components), 0.0f);
		if (accessor.bufferView < 0) return ReadSparse(model, accessor, components, out);   // zeros but for these

		const tinygltf::BufferView& view = model.bufferViews[size_t(accessor.bufferView)];
		const tinygltf::Buffer& buffer = model.buffers[size_t(view.buffer)];
		const int componentSize = tinygltf::GetComponentSizeInBytes(uint32_t(accessor.componentType));
		if (componentSize <= 0) return false;
		const size_t elementSize = size_t(componentSize) * size_t(components);
		const size_t stride = view.byteStride ? view.byteStride : elementSize;
		const size_t start = view.byteOffset + accessor.byteOffset;
		if (accessor.count > 0 && start + stride * (accessor.count - 1) + elementSize > buffer.data.size()) return false;

		for (size_t i = 0; i < accessor.count; ++i)
		{
			const unsigned char* element = buffer.data.data() + start + stride * i;
			for (int c = 0; c < components; ++c)
			{
				if (!ReadNumber(accessor, element + size_t(c) * size_t(componentSize), out[i * size_t(components) + size_t(c)])) return false;
			}
		}
		return ReadSparse(model, accessor, components, out);
	}

	bool ReadIndices(const tinygltf::Model& model, int accessorIndex, std::vector<uint32>& out)
	{
		if (accessorIndex < 0 || accessorIndex >= int(model.accessors.size())) return false;
		const tinygltf::Accessor& accessor = model.accessors[size_t(accessorIndex)];
		if (accessor.type != TINYGLTF_TYPE_SCALAR || accessor.bufferView < 0) return false;

		const tinygltf::BufferView& view = model.bufferViews[size_t(accessor.bufferView)];
		const tinygltf::Buffer& buffer = model.buffers[size_t(view.buffer)];
		const int size = tinygltf::GetComponentSizeInBytes(uint32_t(accessor.componentType));
		if (size != 1 && size != 2 && size != 4) return false;
		const size_t stride = view.byteStride ? view.byteStride : size_t(size);
		const size_t start = view.byteOffset + accessor.byteOffset;
		if (accessor.count > 0 && start + stride * (accessor.count - 1) + size_t(size) > buffer.data.size()) return false;

		out.resize(accessor.count);
		for (size_t i = 0; i < accessor.count; ++i)
		{
			const unsigned char* p = buffer.data.data() + start + stride * i;
			if (size == 1) out[i] = *p;
			else if (size == 2) { uint16_t v; std::memcpy(&v, p, 2); out[i] = v; }
			else std::memcpy(&out[i], p, 4);
		}
		return true;
	}

	void ComputeNormals(std::vector<MeshVertex>& vertices, const std::vector<uint32>& indices)
	{
		for (MeshVertex& v : vertices) v.Normal = glm::vec3(0.0f);
		for (size_t i = 0; i + 2 < indices.size(); i += 3)
		{
			MeshVertex& a = vertices[indices[i]];
			MeshVertex& b = vertices[indices[i + 1]];
			MeshVertex& c = vertices[indices[i + 2]];
			const glm::vec3 n = glm::cross(b.Position - a.Position, c.Position - a.Position);   // area weighted
			a.Normal += n; b.Normal += n; c.Normal += n;
		}
		for (MeshVertex& v : vertices)
		{
			const float length = glm::length(v.Normal);
			v.Normal = length > 1e-12f ? v.Normal / length : glm::vec3(0.0f, 1.0f, 0.0f);
		}
	}

	bool ConvertPrimitive(const tinygltf::Model& model, const tinygltf::Primitive& primitive, ModelPrimitive& out, std::string& warnings)
	{
		if (primitive.mode != TINYGLTF_MODE_TRIANGLES && primitive.mode != -1)
		{
			warnings += "primitive mode " + std::to_string(primitive.mode) + " skipped (triangles only)\n";
			return false;
		}

		auto attribute = [&](const char* name) { auto it = primitive.attributes.find(name); return it != primitive.attributes.end() ? it->second : -1; };

		std::vector<float> positions, normals, uvs;
		if (!ReadFloats(model, attribute("POSITION"), 3, positions) || positions.empty())
		{
			warnings += "primitive without readable POSITION skipped\n";
			return false;
		}
		const size_t count = positions.size() / 3;
		const bool hasNormals = ReadFloats(model, attribute("NORMAL"), 3, normals) && normals.size() == count * 3;
		const bool hasUVs = ReadFloats(model, attribute("TEXCOORD_0"), 2, uvs) && uvs.size() == count * 2;

		std::vector<MeshVertex>& vertices = out.Geometry.Vertices;
		vertices.resize(count);
		for (size_t i = 0; i < count; ++i)
		{
			vertices[i].Position = glm::make_vec3(&positions[i * 3]);
			vertices[i].Normal = hasNormals ? glm::make_vec3(&normals[i * 3]) : glm::vec3(0.0f);
			vertices[i].UV = hasUVs ? glm::make_vec2(&uvs[i * 2]) : glm::vec2(0.0f);
		}

		std::vector<uint32>& indices = out.Geometry.Indices;
		if (primitive.indices >= 0)
		{
			if (!ReadIndices(model, primitive.indices, indices))
			{
				warnings += "primitive with unreadable indices skipped\n";
				return false;
			}
			for (uint32 index : indices)
			{
				if (index >= count)
				{
					warnings += "primitive with out of range indices skipped\n";
					return false;
				}
			}
		}
		else
		{
			indices.resize(count);
			for (size_t i = 0; i < count; ++i) indices[i] = uint32(i);
		}
		indices.resize(indices.size() - indices.size() % 3);

		if (!hasNormals) ComputeNormals(vertices, indices);

		// Skinning: every set of 4 joints and weights; the 8 that pull the most are kept, and add up to 1.
		std::vector<std::pair<std::vector<float>, std::vector<float>>> sets;
		for (int set = 0; set < 8; ++set)
		{
			std::vector<float> joints, weights;
			const std::string index = std::to_string(set);
			if (!ReadFloats(model, attribute(("JOINTS_" + index).c_str()), 4, joints) || joints.size() != count * 4 ||
				!ReadFloats(model, attribute(("WEIGHTS_" + index).c_str()), 4, weights) || weights.size() != count * 4) break;
			sets.emplace_back(std::move(joints), std::move(weights));
		}
		if (!sets.empty())
		{
			std::vector<std::vector<std::pair<float, uint32>>> pulls(count);   // weight, joint
			size_t most = 0;
			for (size_t i = 0; i < count; ++i)
			{
				for (const auto& [joints, weights] : sets)
					for (size_t k = i * 4; k < i * 4 + 4; ++k) if (weights[k] > 0.0f) pulls[i].emplace_back(weights[k], uint32(joints[k] + 0.5f));
				std::stable_sort(pulls[i].begin(), pulls[i].end(), [](const auto& a, const auto& b) { return a.first > b.first; });
				if (pulls[i].size() > 8) pulls[i].resize(8);
				most = std::max(most, pulls[i].size());
			}
			const size_t perVertex = most > 4 ? 2 : 1;
			out.Geometry.SkinPerVertex = uint32(perVertex);
			out.Geometry.Skin.assign(count * perVertex, SkinVertex{ glm::uvec4(0u), glm::vec4(0.0f) });
			for (size_t i = 0; i < count; ++i)
			{
				float sum = 0.0f;
				for (const auto& pull : pulls[i]) sum += pull.first;
				if (sum <= 1e-6f) { out.Geometry.Skin[i * perVertex].Weights.x = 1.0f; continue; }
				for (size_t k = 0; k < pulls[i].size(); ++k)
				{
					SkinVertex& skin = out.Geometry.Skin[i * perVertex + k / 4];
					skin.Joints[glm::length_t(k % 4)] = pulls[i][k].second;
					skin.Weights[glm::length_t(k % 4)] = pulls[i][k].first / sum;
				}
			}
		}

		// Morph targets: how far each vertex moves.
		for (size_t t = 0; t < primitive.targets.size(); ++t)
		{
			MorphTarget target;
			target.Name = "Target " + std::to_string(t);
			auto read = [&](const char* name, std::vector<glm::vec3>& values)
			{
				auto it = primitive.targets[t].find(name);
				std::vector<float> floats;
				if (it == primitive.targets[t].end() || !ReadFloats(model, it->second, 3, floats) || floats.size() != count * 3) return false;
				values.resize(count);
				for (size_t i = 0; i < count; ++i) values[i] = glm::make_vec3(&floats[i * 3]);
				return true;
			};
			const bool moves = read("POSITION", target.Positions);
			if (!read("NORMAL", target.Normals) && moves)
			{
				// Not given: the moved shape's own normals.
				std::vector<MeshVertex> moved = vertices;
				for (size_t i = 0; i < count; ++i) moved[i].Position += target.Positions[i];
				std::vector<MeshVertex> still = vertices;
				ComputeNormals(moved, indices);
				ComputeNormals(still, indices);
				target.Normals.resize(count);
				for (size_t i = 0; i < count; ++i) target.Normals[i] = moved[i].Normal - still[i].Normal;
			}
			out.Geometry.Morphs.push_back(std::move(target));
		}
		out.Material = primitive.material;
		return !indices.empty();
	}

	void ReadNodeTransform(const tinygltf::Node& node, ModelNode& out)
	{
		if (node.matrix.size() == 16)
		{
			glm::mat4 m(1.0f);
			for (int i = 0; i < 16; ++i) glm::value_ptr(m)[i] = float(node.matrix[size_t(i)]);   // column major, like glm
			glm::vec3 skew;
			glm::vec4 perspective;
			glm::decompose(m, out.Scale, out.Rotation, out.Position, skew, perspective);
			return;
		}
		if (node.translation.size() == 3) out.Position = { float(node.translation[0]), float(node.translation[1]), float(node.translation[2]) };
		if (node.rotation.size() == 4) out.Rotation = glm::quat(float(node.rotation[3]), float(node.rotation[0]), float(node.rotation[1]), float(node.rotation[2]));   // glTF: x, y, z, w
		if (node.scale.size() == 3) out.Scale = { float(node.scale[0]), float(node.scale[1]), float(node.scale[2]) };
	}

	std::string UriDecode(const std::string& uri)
	{
		std::string result;
		for (size_t i = 0; i < uri.size(); ++i)
		{
			if (uri[i] == '%' && i + 2 < uri.size())
			{
				result += char(std::stoi(uri.substr(i + 1, 2), nullptr, 16));
				i += 2;
			}
			else
			{
				result += uri[i];
			}
		}
		return result;
	}
}

bool GltfImporter::Import(const std::string& path, ModelData& out, std::string* error, std::string* warnings)
{
	out = {};
	auto fail = [&](const std::string& message) { if (error) *error = "'" + path + "': " + message; return false; };

	std::vector<byte> file;
	if (!ReadAssetFile(path, file))
	{
		return fail("cannot read the file");
	}

	tinygltf::TinyGLTF loader;

	// Every file goes through the engine (VFS or disk), so "Models://" paths work for buffers too.
	tinygltf::FsCallbacks fs{};
	fs.FileExists = [](const std::string& p, void*) { return AssetFileExists(p); };
	fs.ExpandFilePath = [](const std::string& p, void*) { return p; };
	fs.ReadWholeFile = [](std::vector<unsigned char>* bytes, std::string* err, const std::string& p, void*)
	{
		if (ReadAssetFile(p, *bytes)) return true;
		if (err) *err += "cannot read '" + p + "'\n";
		return false;
	};
	fs.WriteWholeFile = [](std::string* err, const std::string&, const std::vector<unsigned char>&, void*) { if (err) *err += "writing is not supported\n"; return false; };
	fs.GetFileSizeInBytes = [](size_t* size, std::string* err, const std::string& p, void*)
	{
		std::vector<byte> bytes;
		if (!ReadAssetFile(p, bytes)) { if (err) *err += "cannot read '" + p + "'\n"; return false; }
		*size = bytes.size();
		return true;
	};
	fs.user_data = nullptr;
	loader.SetFsCallbacks(fs);

	loader.SetImageLoader([](tinygltf::Image* image, const int, std::string* err, std::string*, int, int, const unsigned char* bytes, int size, void*)
	{
		Image decoded;
		std::string message;
		if (!ImageLoader::Decode(bytes, size_t(size), decoded, &message))
		{
			if (err) *err += "image '" + image->name + image->uri.substr(0, 64) + "': " + message + "\n";
			return false;
		}
		image->width = int(decoded.Width);
		image->height = int(decoded.Height);
		image->component = 4;
		image->bits = 8;
		image->pixel_type = TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE;
		image->image = std::move(decoded.Pixels);
		return true;
	}, nullptr);

	tinygltf::Model model;
	std::string err, warn;
	const std::string directory = AssetDirectory(path);
	const bool binary = file.size() >= 4 && std::memcmp(file.data(), "glTF", 4) == 0;
	const bool ok = binary
		? loader.LoadBinaryFromMemory(&model, &err, &warn, file.data(), unsigned(file.size()), directory)
		: loader.LoadASCIIFromString(&model, &err, &warn, reinterpret_cast<const char*>(file.data()), unsigned(file.size()), directory);

	std::string notes = warn;
	if (!ok)
	{
		return fail(err.empty() ? "invalid glTF" : err);
	}

	// ---- Images ----
	for (size_t i = 0; i < model.images.size(); ++i)
	{
		const tinygltf::Image& source = model.images[i];
		ModelImage image;
		if (source.width > 0 && source.height > 0 && source.image.size() == size_t(source.width) * size_t(source.height) * 4)
		{
			image.Pixels.Width = uint32(source.width);
			image.Pixels.Height = uint32(source.height);
			image.Pixels.Pixels = source.image;
		}
		if (!source.uri.empty() && source.uri.rfind("data:", 0) != 0)
		{
			image.SourcePath = AssetJoin(directory, UriDecode(source.uri));
		}
		out.Images.push_back(std::move(image));
	}

	// ---- Materials ----
	// glTF texture index -> image index (-1 when missing or not decoded).
	bool otherUVSet = false;
	auto imageOf = [&](int texture, int texCoord) -> int
	{
		if (texture < 0 || texture >= int(model.textures.size())) return -1;
		otherUVSet |= texCoord != 0;
		const int image = model.textures[size_t(texture)].source;
		return image >= 0 && image < int(out.Images.size()) && out.Images[size_t(image)].Pixels.IsValid() ? image : -1;
	};

	for (const tinygltf::Material& source : model.materials)
	{
		const tinygltf::PbrMetallicRoughness& pbr = source.pbrMetallicRoughness;
		ModelMaterial material;
		material.Name = source.name;
		if (pbr.baseColorFactor.size() == 4)
		{
			material.BaseColor = { float(pbr.baseColorFactor[0]), float(pbr.baseColorFactor[1]), float(pbr.baseColorFactor[2]), float(pbr.baseColorFactor[3]) };
		}
		material.BaseColorImage = imageOf(pbr.baseColorTexture.index, pbr.baseColorTexture.texCoord);
		material.Metallic = float(pbr.metallicFactor);
		material.Roughness = float(pbr.roughnessFactor);
		material.MetallicRoughnessImage = imageOf(pbr.metallicRoughnessTexture.index, pbr.metallicRoughnessTexture.texCoord);
		material.NormalImage = imageOf(source.normalTexture.index, source.normalTexture.texCoord);
		material.NormalScale = float(source.normalTexture.scale);
		material.OcclusionImage = imageOf(source.occlusionTexture.index, source.occlusionTexture.texCoord);
		material.OcclusionStrength = float(source.occlusionTexture.strength);
		material.EmissiveImage = imageOf(source.emissiveTexture.index, source.emissiveTexture.texCoord);
		material.AlphaMode = source.alphaMode.empty() ? std::string("OPAQUE") : source.alphaMode;
		material.AlphaCutoff = float(source.alphaCutoff);
		material.DoubleSided = source.doubleSided;
		if (source.emissiveFactor.size() == 3)
		{
			material.Emissive = { float(source.emissiveFactor[0]), float(source.emissiveFactor[1]), float(source.emissiveFactor[2]) };
		}
		if (auto it = source.extensions.find("KHR_materials_emissive_strength"); it != source.extensions.end() && it->second.Has("emissiveStrength"))
		{
			material.Emissive *= float(it->second.Get("emissiveStrength").GetNumberAsDouble());
		}
		out.Materials.push_back(std::move(material));
	}
	if (otherUVSet) notes += "textures on a second UV set use the first one\n";

	// ---- Meshes ----
	for (const tinygltf::Mesh& source : model.meshes)
	{
		ModelMesh mesh;
		mesh.Name = source.name;
		for (const tinygltf::Primitive& primitive : source.primitives)
		{
			ModelPrimitive converted;
			if (ConvertPrimitive(model, primitive, converted, notes))
			{
				if (converted.Material >= int(out.Materials.size())) converted.Material = -1;
				// Their names are a convention of the exporters (mesh.extras.targetNames).
				if (source.extras.Has("targetNames"))
				{
					const tinygltf::Value& names = source.extras.Get("targetNames");
					for (size_t t = 0; t < converted.Geometry.Morphs.size() && t < names.ArrayLen(); ++t)
						if (names.Get(int(t)).IsString()) converted.Geometry.Morphs[t].Name = names.Get(int(t)).Get<std::string>();
				}
				mesh.Primitives.push_back(std::move(converted));
			}
		}
		for (double weight : source.weights) mesh.MorphWeights.push_back(float(weight));
		out.Meshes.push_back(std::move(mesh));
	}

	// ---- Nodes of the default scene (parents first) ----
	std::vector<int> roots;
	const int sceneIndex = model.defaultScene >= 0 ? model.defaultScene : 0;
	if (sceneIndex < int(model.scenes.size()))
	{
		roots = model.scenes[size_t(sceneIndex)].nodes;
	}
	else
	{
		// No scene: every node that is nobody's child is a root.
		std::vector<bool> isChild(model.nodes.size(), false);
		for (const tinygltf::Node& node : model.nodes)
			for (int child : node.children) if (child >= 0 && child < int(isChild.size())) isChild[size_t(child)] = true;
		for (size_t i = 0; i < model.nodes.size(); ++i) if (!isChild[i]) roots.push_back(int(i));
	}

	std::vector<bool> visited(model.nodes.size(), false);
	std::vector<int> nodeIndex(model.nodes.size(), -1);   // glTF node -> ModelData::Nodes
	std::function<void(int, int)> visit = [&](int gltfNode, int parent)
	{
		if (gltfNode < 0 || gltfNode >= int(model.nodes.size()) || visited[size_t(gltfNode)]) return;   // also guards cycles
		visited[size_t(gltfNode)] = true;

		const tinygltf::Node& source = model.nodes[size_t(gltfNode)];
		ModelNode node;
		node.Name = source.name.empty() ? "Node " + std::to_string(gltfNode) : source.name;
		node.Parent = parent;
		node.Mesh = source.mesh >= 0 && source.mesh < int(out.Meshes.size()) ? source.mesh : -1;
		ReadNodeTransform(source, node);
		for (double weight : source.weights) node.MorphWeights.push_back(float(weight));
		node.Skin = source.mesh >= 0 && source.skin >= 0 && source.skin < int(model.skins.size()) ? source.skin : -1;

		const int index = int(out.Nodes.size());
		nodeIndex[size_t(gltfNode)] = index;
		out.Nodes.push_back(std::move(node));
		for (int child : source.children) visit(child, index);
	};
	for (int root : roots) visit(root, -1);

	// ---- Skins: joints (as our node indices) and their inverse bind matrices ----
	for (const tinygltf::Skin& source : model.skins)
	{
		ModelSkin skin;
		skin.Name = source.name;
		std::vector<float> matrices;
		const bool hasMatrices = ReadFloats(model, source.inverseBindMatrices, 16, matrices) && matrices.size() == source.joints.size() * 16;
		for (size_t j = 0; j < source.joints.size(); ++j)
		{
			const int gltfJoint = source.joints[j];
			skin.Joints.push_back(gltfJoint >= 0 && gltfJoint < int(nodeIndex.size()) ? nodeIndex[size_t(gltfJoint)] : -1);
			skin.InverseBind.push_back(hasMatrices ? glm::make_mat4(&matrices[j * 16]) : glm::mat4(1.0f));
		}
		out.Skins.push_back(std::move(skin));
	}

	// ---- Animations: translation / rotation / scale / morph weight channels of our nodes ----
	for (size_t a = 0; a < model.animations.size(); ++a)
	{
		const tinygltf::Animation& source = model.animations[a];
		ModelAnimation clip;
		clip.Name = source.name.empty() ? "Animation " + std::to_string(a) : source.name;
		for (const tinygltf::AnimationChannel& channel : source.channels)
		{
			if (channel.sampler < 0 || channel.sampler >= int(source.samplers.size())) continue;
			if (channel.target_node < 0 || channel.target_node >= int(nodeIndex.size()) || nodeIndex[size_t(channel.target_node)] < 0) continue;
			ModelAnimationChannel out_channel;
			out_channel.Node = nodeIndex[size_t(channel.target_node)];
			int components = 3;
			if (channel.target_path == "translation") out_channel.Target = ModelAnimationChannel::Property::Translation;
			else if (channel.target_path == "rotation") { out_channel.Target = ModelAnimationChannel::Property::Rotation; components = 4; }
			else if (channel.target_path == "scale") out_channel.Target = ModelAnimationChannel::Property::Scale;
			else if (channel.target_path == "weights") { out_channel.Target = ModelAnimationChannel::Property::Weights; components = 1; }
			else continue;
			const tinygltf::AnimationSampler& sampler = source.samplers[size_t(channel.sampler)];
			std::vector<float> values;
			if (!ReadFloats(model, sampler.input, 1, out_channel.Times) || out_channel.Times.empty()) continue;
			if (!ReadFloats(model, sampler.output, components, values)) continue;
			const size_t keys = out_channel.Times.size();
			const bool cubic = sampler.interpolation == "CUBICSPLINE";   // its keys: in-tangents, values, out-tangents
			const auto mode = cubic ? ModelAnimationChannel::Interpolation::Cubic :
				sampler.interpolation == "STEP" ? ModelAnimationChannel::Interpolation::Step : ModelAnimationChannel::Interpolation::Linear;
			if (components == 1)
			{
				// Morph weights: one value per target for each key.
				const size_t perKey = values.size() / keys;
				const size_t targets = cubic ? perKey / 3 : perKey;
				if (targets == 0 || values.size() != keys * perKey) continue;
				out_channel.Mode = mode;
				for (size_t k = 0; k < keys; ++k)
				{
					const float* v = &values[k * perKey + (cubic ? targets : 0)];
					out_channel.Weights.insert(out_channel.Weights.end(), v, v + targets);
					if (!cubic) continue;
					out_channel.WeightTangentsIn.insert(out_channel.WeightTangentsIn.end(), v - targets, v);
					out_channel.WeightTangentsOut.insert(out_channel.WeightTangentsOut.end(), v + targets, v + 2 * targets);
				}
				clip.Duration = std::max(clip.Duration, out_channel.Times.back());
				clip.Channels.push_back(std::move(out_channel));
				continue;
			}
			if (values.size() != keys * size_t(components) * (cubic ? 3u : 1u)) continue;
			out_channel.Mode = mode;
			for (size_t k = 0; k < keys; ++k)
			{
				const float* v = &values[(cubic ? k * 3 + 1 : k) * size_t(components)];
				auto read = [&](const float* from) { return components == 4 ? glm::vec4(from[0], from[1], from[2], from[3]) : glm::vec4(from[0], from[1], from[2], 0.0f); };
				out_channel.Values.push_back(read(v));
				if (!cubic) continue;
				out_channel.TangentsIn.push_back(read(v - components));
				out_channel.TangentsOut.push_back(read(v + components));
			}
			clip.Duration = std::max(clip.Duration, out_channel.Times.back());
			clip.Channels.push_back(std::move(out_channel));
		}
		if (!clip.Channels.empty()) out.Animations.push_back(std::move(clip));
	}
	if (warnings) *warnings = notes;
	return true;
}
