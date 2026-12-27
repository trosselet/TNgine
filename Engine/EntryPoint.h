#ifndef ENTRY_POINT_H__INCLUDED
#define ENTRY_POINT_H__INCLUDED

// Include this header in exactly ONE .cpp of your game, after defining
// TNgine::CreateApplication(). It provides main().

#include "Application.h"

#include <exception>

#include <Platform/OS/PlatformUtils.h>

int main(int argc, char** argv)
try
{
	TNgine::Application* app = TNgine::CreateApplication(argc, argv);

	if (!app)
	{
		return 1;
	}

	const bool valid = app->IsValid();
	app->Run();
	delete app;

	return valid ? 0 : 1;
}
catch (const std::exception& e)
{
	CLOG_ERROR("Stopped by an error: {}", e.what());
	TNgine::Platform::ShowError("TNgine", std::string("The program was stopped by an error:\n\n") + e.what());
	return 1;
}

#endif // !ENTRY_POINT_H__INCLUDED
