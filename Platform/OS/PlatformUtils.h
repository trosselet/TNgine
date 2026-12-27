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

	// Shows a file in the system file browser (Explorer / Finder / the default one), selected
	// where the platform allows it. Does not wait. False when it could not be started.
	bool ShowInFileBrowser(const std::string& path);

	// Opens a file with the application the system associates with it (a .cpp in the IDE or
	// editor, an image in the viewer...). Does not wait. False when it could not be started.
	bool OpenWithDefaultApp(const std::string& path);

	// Tells the user about an error that keeps the program from running: a message box on Windows
	// (a program started from the Explorer has no console), stderr elsewhere. Waits for OK.
	void ShowError(const std::string& title, const std::string& text);

	// Moves a file to the recycle bin / trash (recoverable), instead of deleting it for good.
	// False when the platform has no trash or the move failed (the file is then left alone).
	bool MoveToTrash(const std::string& path);
}

#endif // !PLATFORM_UTILS_H__INCLUDED
