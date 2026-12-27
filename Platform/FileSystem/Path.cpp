#include "Path.h" 

TNgine::FileSystem::Path::Path(const char* path) : m_Path(path)
{
}

TNgine::FileSystem::Path::Path(const std::string& path) : m_Path(path)
{
}

std::string TNgine::FileSystem::Path::String() const
{
	return Generic(m_Path);
}

TNgine::FileSystem::Path TNgine::FileSystem::Path::Parent() const
{
	return Path(Generic(m_Path.parent_path()));
}

std::string TNgine::FileSystem::Path::Filename() const
{
	return Generic(m_Path.filename());
}

std::string TNgine::FileSystem::Path::Extension() const
{
	return Generic(m_Path.extension());
}

TNgine::FileSystem::Path TNgine::FileSystem::Path::LexicallyRelative(const Path& base) const
{
	return Path(Generic(m_Path.lexically_relative(base.m_Path)));
}

bool TNgine::FileSystem::Path::IsAbsolute() const
{
	return m_Path.is_absolute();
}

bool TNgine::FileSystem::Path::IsRelative() const
{
	return m_Path.is_relative();
}

TNgine::FileSystem::Path TNgine::FileSystem::Path::Normalize() const
{
	std::filesystem::path p(m_Path);

	p = p.lexically_normal();

	return Path(Generic(p));
}

bool TNgine::FileSystem::Path::Exists() const
{
	return std::filesystem::exists(m_Path);
}

bool TNgine::FileSystem::Path::HasExtension() const
{
	return m_Path.has_extension();
}

bool TNgine::FileSystem::Path::Empty() const
{
	return m_Path.empty();
}

std::string TNgine::FileSystem::Path::Stem() const
{
	return Generic(m_Path.stem());
}

TNgine::FileSystem::Path TNgine::FileSystem::Path::Absolute() const
{
	return Path(Generic(std::filesystem::absolute(m_Path)));
}

TNgine::FileSystem::Path TNgine::FileSystem::Path::Relative(const Path& base) const
{
	return Path(Generic(std::filesystem::relative(m_Path, base.m_Path)));
}

bool TNgine::FileSystem::Path::StartsWith(const Path& prefix) const
{
	std::string thisPath = Normalize().String();
	std::string otherPath = prefix.Normalize().String();


	return thisPath.starts_with(otherPath);
}