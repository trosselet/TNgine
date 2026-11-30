// TNgineHeaderTool: reads a script module's sources and writes the fields each script shows in
// the editor (see ScriptFieldScanner.h). Run by the build before the module compiles, so it also
// runs on every live-coding rebuild.
//
//   TNgineHeaderTool <script source dir> <generated header> <stamp file>
//
// The header is only rewritten when it changes (no needless recompilation); the stamp always is.

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "ScriptFieldScanner.h"

namespace fs = std::filesystem;
using namespace TNgine::HeaderTool;

namespace
{
	fs::path FromUtf8(const char* text)
	{
		const std::string s(text);
		return fs::path(std::u8string(s.begin(), s.end()));
	}

	bool ReadFile(const fs::path& path, std::string& out)
	{
		std::ifstream in(path, std::ios::binary);
		if (!in) return false;
		std::ostringstream text;
		text << in.rdbuf();
		out = text.str();
		return true;
	}
}

int main(int argc, char** argv)
{
	if (argc != 4)
	{
		std::cerr << "usage: TNgineHeaderTool <script source dir> <generated header> <stamp file>\n";
		return 2;
	}
	const fs::path sourceDir = FromUtf8(argv[1]);
	const fs::path header = FromUtf8(argv[2]);
	const fs::path stamp = FromUtf8(argv[3]);

	std::vector<fs::path> files;
	std::error_code ec;
	for (auto it = fs::recursive_directory_iterator(sourceDir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
	{
		const std::string ext = it->path().extension().string();
		if (it->is_regular_file() && (ext == ".cpp" || ext == ".h" || ext == ".hpp" || ext == ".cc" || ext == ".cxx")) files.push_back(it->path());
	}
	if (ec)
	{
		std::cerr << "TNgineHeaderTool: cannot read " << sourceDir.string() << ": " << ec.message() << "\n";
		return 1;
	}
	std::sort(files.begin(), files.end());   // stable output

	ScanResult result;
	for (const fs::path& file : files)
	{
		std::string text;
		if (!ReadFile(file, text))
		{
			std::cerr << "TNgineHeaderTool: cannot read " << file.string() << "\n";
			return 1;
		}
		ScanSource(text, file.generic_string(), result);
	}
	for (const std::string& warning : result.Warnings) std::cerr << warning << "\n";

	const std::string generated = GenerateHeader(result);
	std::string previous;
	fs::create_directories(header.parent_path(), ec);
	if (!ReadFile(header, previous) || previous != generated)
	{
		std::ofstream out(header, std::ios::binary | std::ios::trunc);
		out << generated;
		if (!out)
		{
			std::cerr << "TNgineHeaderTool: cannot write " << header.string() << "\n";
			return 1;
		}
	}
	std::ofstream(stamp, std::ios::binary | std::ios::trunc) << "ok\n";
	return 0;
}
