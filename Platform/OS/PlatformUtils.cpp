#include "PlatformUtils.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <vector>

#if defined(TNGINE_OS_WINDOWS)
	#include <Windows.h>
	#include <shellapi.h>
#elif defined(TNGINE_OS_MAC)
	#include <mach-o/dyld.h>
	#include <climits>
#elif defined(TNGINE_OS_LINUX)
	#include <unistd.h>
	#include <climits>
#endif

#if defined(TNGINE_OS_LINUX) || defined(TNGINE_OS_MAC)
	#include <sys/wait.h>
#endif

TNgine::FileSystem::Path TNgine::Platform::GetExecutableDirectory()
{
	std::filesystem::path exePath;

#if defined(TNGINE_OS_WINDOWS)
	std::vector<wchar_t> buffer(MAX_PATH);
	while (true)
	{
		DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
		if (length == 0)
		{
			break;
		}
		if (length < buffer.size())
		{
			exePath = std::filesystem::path(std::wstring(buffer.data(), length));
			break;
		}
		buffer.resize(buffer.size() * 2);
	}
#elif defined(TNGINE_OS_MAC)
	uint32_t size = 0;
	_NSGetExecutablePath(nullptr, &size);
	std::vector<char> buffer(size + 1, '\0');
	if (_NSGetExecutablePath(buffer.data(), &size) == 0)
	{
		std::error_code ec;
		exePath = std::filesystem::canonical(buffer.data(), ec);
		if (ec)
		{
			exePath = buffer.data();
		}
	}
#elif defined(TNGINE_OS_LINUX)
	std::error_code ec;
	exePath = std::filesystem::read_symlink("/proc/self/exe", ec);
#endif

	if (exePath.empty())
	{
		return FileSystem::Path(std::filesystem::current_path().generic_string());
	}

	return FileSystem::Path(exePath.parent_path().generic_string());
}

std::string TNgine::Platform::GetEnv(const char* name)
{
#if defined(TNGINE_OS_WINDOWS)
	char* value = nullptr;
	size_t length = 0;
	if (_dupenv_s(&value, &length, name) == 0 && value)
	{
		std::string result(value);
		free(value);
		return result;
	}
	return {};
#else
	const char* value = std::getenv(name);
	return value ? std::string(value) : std::string();
#endif
}

void TNgine::Platform::SetEnv(const char* name, const std::string& value)
{
#if defined(TNGINE_OS_WINDOWS)
	_putenv_s(name, value.c_str());
	// Child processes created with CreateProcess inherit the Win32 environment block.
	SetEnvironmentVariableA(name, value.c_str());
#else
	setenv(name, value.c_str(), 1);
#endif
}

int TNgine::Platform::RunProcess(const std::string& commandLine, std::string& output)
{
	output.clear();

#if defined(TNGINE_OS_WINDOWS)
	// CreateProcess + pipe: no cmd.exe quoting pitfalls, no console window flash.
	SECURITY_ATTRIBUTES sa{ sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE };

	HANDLE readPipe = nullptr;
	HANDLE writePipe = nullptr;
	if (!CreatePipe(&readPipe, &writePipe, &sa, 0))
	{
		return -1;
	}
	SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

	STARTUPINFOW si{};
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESTDHANDLES;
	si.hStdOutput = writePipe;
	si.hStdError = writePipe;
	si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

	PROCESS_INFORMATION pi{};

	int wideLength = MultiByteToWideChar(CP_UTF8, 0, commandLine.c_str(), -1, nullptr, 0);
	std::vector<wchar_t> wideCommand(static_cast<size_t>(wideLength));
	MultiByteToWideChar(CP_UTF8, 0, commandLine.c_str(), -1, wideCommand.data(), wideLength);

	BOOL created = CreateProcessW(nullptr, wideCommand.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
	CloseHandle(writePipe);

	if (!created)
	{
		CloseHandle(readPipe);
		return -1;
	}

	char buffer[4096];
	DWORD bytesRead = 0;
	while (ReadFile(readPipe, buffer, sizeof(buffer), &bytesRead, nullptr) && bytesRead > 0)
	{
		output.append(buffer, bytesRead);
	}
	CloseHandle(readPipe);

	WaitForSingleObject(pi.hProcess, INFINITE);

	DWORD exitCode = 1;
	GetExitCodeProcess(pi.hProcess, &exitCode);

	CloseHandle(pi.hProcess);
	CloseHandle(pi.hThread);

	return static_cast<int>(exitCode);
#else
	std::string command = commandLine + " 2>&1";
	FILE* pipe = popen(command.c_str(), "r");
	if (!pipe)
	{
		return -1;
	}

	char buffer[4096];
	size_t bytesRead = 0;
	while ((bytesRead = fread(buffer, 1, sizeof(buffer), pipe)) > 0)
	{
		output.append(buffer, bytesRead);
	}

	int status = pclose(pipe);
	if (status == -1)
	{
		return -1;
	}
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

bool TNgine::Platform::ShowInFileBrowser(const std::string& path)
{
#if defined(TNGINE_OS_WINDOWS)
	// explorer /select,"C:\dir\file" (backslashes only).
	std::string native = path;
	for (char& c : native) if (c == '/') c = '\\';
	const std::string arguments = "/select,\"" + native + "\"";
	const int size = MultiByteToWideChar(CP_UTF8, 0, arguments.c_str(), -1, nullptr, 0);
	std::wstring wide(static_cast<size_t>(std::max(size, 1)), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, arguments.c_str(), -1, wide.data(), size);
	return reinterpret_cast<intptr_t>(ShellExecuteW(nullptr, L"open", L"explorer.exe", wide.c_str(), nullptr, SW_SHOWNORMAL)) > 32;
#elif defined(TNGINE_OS_MAC)
	const std::string command = "open -R \"" + path + "\" &";
	return std::system(command.c_str()) == 0;
#else
	std::string directory = path;
	const size_t slash = directory.find_last_of('/');
	if (slash != std::string::npos) directory.resize(slash);
	const std::string command = "xdg-open \"" + directory + "\" &";
	return std::system(command.c_str()) == 0;
#endif
}

bool TNgine::Platform::OpenWithDefaultApp(const std::string& path)
{
#if defined(TNGINE_OS_WINDOWS)
	std::string native = path;
	for (char& c : native) if (c == '/') c = '\\';
	const int size = MultiByteToWideChar(CP_UTF8, 0, native.c_str(), -1, nullptr, 0);
	std::wstring wide(static_cast<size_t>(std::max(size, 1)), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, native.c_str(), -1, wide.data(), size);
	return reinterpret_cast<intptr_t>(ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
#elif defined(TNGINE_OS_MAC)
	const std::string command = "open \"" + path + "\" &";
	return std::system(command.c_str()) == 0;
#else
	const std::string command = "xdg-open \"" + path + "\" &";
	return std::system(command.c_str()) == 0;
#endif
}

void TNgine::Platform::ShowError(const std::string& title, const std::string& text)
{
#if defined(TNGINE_OS_WINDOWS)
	auto widen = [](const std::string& utf8)
	{
		const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
		std::wstring wide(static_cast<size_t>(std::max(size, 1)), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, wide.data(), size);
		return wide;
	};
	MessageBoxW(nullptr, widen(text).c_str(), widen(title).c_str(), MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
#else
	std::fprintf(stderr, "%s\n\n%s\n", title.c_str(), text.c_str());
#endif
}

bool TNgine::Platform::MoveToTrash(const std::string& path)
{
#if defined(TNGINE_OS_WINDOWS)
	std::string native = path;
	for (char& c : native) if (c == '/') c = '\\';
	const int size = MultiByteToWideChar(CP_UTF8, 0, native.c_str(), -1, nullptr, 0);
	if (size <= 0) return false;
	// SHFileOperation wants a double-NUL-terminated list.
	std::wstring list(static_cast<size_t>(size) + 1, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, native.c_str(), -1, list.data(), size);

	SHFILEOPSTRUCTW operation{};
	operation.wFunc = FO_DELETE;
	operation.pFrom = list.c_str();
	operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
	return SHFileOperationW(&operation) == 0 && !operation.fAnyOperationsAborted;
#elif defined(TNGINE_OS_MAC)
	const std::string command = "osascript -e 'tell application \"Finder\" to delete POSIX file \"" + path + "\"' >/dev/null 2>&1";
	return std::system(command.c_str()) == 0;
#else
	const std::string command = "gio trash \"" + path + "\" >/dev/null 2>&1";
	return std::system(command.c_str()) == 0;
#endif
}
