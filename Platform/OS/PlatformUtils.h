#ifndef PLATFORM_UTILS_H__INCLUDED
#define PLATFORM_UTILS_H__INCLUDED

#include <string>
#include <Platform/FileSystem/Path.h>

namespace TNgine::Platform
{
	// Directory containing the running executable (not the working directory,
	// which depends on how the program was launched).
	FileSystem::Path GetExecutableDirectory();

	// Reads an environment variable; empty string if unset.
	std::string GetEnv(const char* name);

	// Sets an environment variable for this process (inherited by child processes).
	void SetEnv(const char* name, const std::string& value);

	// Runs a command line, waits for it and captures stdout+stderr.
	// Returns the process exit code, or -1 if it could not be started.
	int RunProcess(const std::string& commandLine, std::string& output);
}

#endif // !PLATFORM_UTILS_H__INCLUDED
