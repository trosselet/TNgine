#include <fstream>
#include <memory>
#include <string>

#include <doctest/doctest.h>

#include <Platform/FileSystem/VirtualFileSystem.h>

#include "TestHelpers.h"

using namespace TNgine;
using namespace TNgine::FileSystem;

namespace
{
	DynArray<byte> Bytes(const std::string& text)
	{
		DynArray<byte> data;
		for (char c : text) data.PushBack(static_cast<byte>(c));
		return data;
	}

	// Mounts for the duration of a test, then removes them (the VFS is a singleton).
	struct ScopedMount
	{
		std::string Root;
		ScopedMount(const std::string& root, std::shared_ptr<IVirtualProvider> provider) : Root(root) { VirtualFileSystem::Instance().Mount(root, std::move(provider)); }
		~ScopedMount() { VirtualFileSystem::Instance().Unmount(Root); }
	};
}

TEST_SUITE("FileSystem")
{
	TEST_CASE("Path: parts and normalization")
	{
		const Path path("Assets/Shaders/../Textures/brick.png");
		CHECK(path.Filename() == "brick.png");
		CHECK(path.Extension() == ".png");
		CHECK(path.Stem() == "brick");
		CHECK(path.HasExtension());
		CHECK(path.Normalize().String() == "Assets/Textures/brick.png");
		CHECK((Path("Assets") / Path("a.txt")).String() == "Assets/a.txt");
		CHECK(Path().Empty());
	}

	TEST_CASE("VFS: memory provider read and missing files")
	{
		auto memory = std::make_shared<MemoryFileProvider>();
		memory->RegisterFile(Path("hello.txt"), Bytes("Hello VFS"));
		ScopedMount mount("TestMem://", memory);

		auto& vfs = VirtualFileSystem::Instance();
		CHECK(vfs.Exists(Path("TestMem://hello.txt")));
		CHECK_FALSE(vfs.Exists(Path("TestMem://nope.txt")));

		std::string text;
		REQUIRE(vfs.ReadText(Path("TestMem://hello.txt"), text));
		CHECK(text == "Hello VFS");
		CHECK_FALSE(vfs.ReadText(Path("TestMem://nope.txt"), text));
	}

	TEST_CASE("Memory file handle: partial reads, seek, write")
	{
		auto memory = std::make_shared<MemoryFileProvider>();
		memory->RegisterFile(Path("data.bin"), Bytes("0123456789"));
		ScopedMount mount("TestHandle://", memory);

		auto handle = VirtualFileSystem::Instance().Open(Path("TestHandle://data.bin"), FileMode::Read);
		REQUIRE(handle);
		CHECK(handle->Size() == 10);

		char buffer[16] = {};
		CHECK(handle->Read(buffer, 4) == 4);              // bytes read, not bytes left
		CHECK(std::string(buffer, 4) == "0123");
		CHECK(handle->Tell() == 4);
		CHECK(handle->Read(buffer, 100) == 6);            // short read at the end
		CHECK(handle->Read(buffer, 1) == 0);

		handle->Seek(-3, SeekMode::End);
		CHECK(handle->Tell() == 7);
		handle->Seek(-2, SeekMode::Current);
		CHECK(handle->Tell() == 5);
		handle->Seek(100, SeekMode::Begin);               // clamped
		CHECK(handle->Tell() == 10);
		handle->Seek(-100, SeekMode::Current);
		CHECK(handle->Tell() == 0);

		CHECK(handle->Write("AB", 2) == 2);
		handle->Seek(0);
		CHECK(handle->Read(buffer, 3) == 3);
		CHECK(std::string(buffer, 3) == "AB2");
	}

	TEST_CASE("VFS: overlay, the most recent mount wins")
	{
		auto base = std::make_shared<MemoryFileProvider>();
		base->RegisterFile(Path("config.txt"), Bytes("base"));
		base->RegisterFile(Path("only_base.txt"), Bytes("from base"));
		auto patch = std::make_shared<MemoryFileProvider>();
		patch->RegisterFile(Path("config.txt"), Bytes("patched"));

		ScopedMount first("TestOverlay://", base);
		VirtualFileSystem::Instance().Mount("TestOverlay://", patch);   // same root, newer

		std::string text;
		REQUIRE(VirtualFileSystem::Instance().ReadText(Path("TestOverlay://config.txt"), text));
		CHECK(text == "patched");
		REQUIRE(VirtualFileSystem::Instance().ReadText(Path("TestOverlay://only_base.txt"), text));
		CHECK(text == "from base");
	}

	TEST_CASE("VFS: disk provider, ResolveDiskPath and ResolveWritePath")
	{
		Tests::TempDirectory temp;
		{
			std::ofstream(temp.Path / "existing.txt") << "on disk";
		}

		ScopedMount mount("TestDisk://", std::make_shared<DiskFileProvider>(Path(temp.Path.generic_string() + "/")));
		auto& vfs = VirtualFileSystem::Instance();

		std::string text;
		REQUIRE(vfs.ReadText(Path("TestDisk://existing.txt"), text));
		CHECK(text == "on disk");

		CHECK(vfs.ResolveDiskPath(Path("TestDisk://existing.txt")).has_value());
		CHECK_FALSE(vfs.ResolveDiskPath(Path("TestDisk://new.txt")).has_value());   // reads need the file

		// Writes resolve even before the file exists (saving a new scene).
		const auto write = vfs.ResolveWritePath(Path("TestDisk://new.txt"));
		REQUIRE(write.has_value());
		CHECK(std::filesystem::path(write->String()).filename() == "new.txt");
		CHECK(std::filesystem::equivalent(std::filesystem::path(write->String()).parent_path(), temp.Path));

		CHECK_FALSE(vfs.ResolveWritePath(Path("NotMounted://x.txt")).has_value());
	}
}
