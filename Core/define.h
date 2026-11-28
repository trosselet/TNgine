#pragma once

/*------------------OS------------------*/
#if defined(_WIN32)
	#define TNGINE_OS_WINDOWS
#elif defined(__APPLE__)
	#define TNGINE_OS_MAC
#elif defined(__linux__)
	#define TNGINE_OS_LINUX
#else
	#error "Unsupported platform!"
#endif
/*--------------------------------------*/

/*---------------Compiler---------------*/
#if defined(_MSC_VER) && !defined(__clang__)
	#define TNGINE_COMPILER_MSVC
	#define TNGINE_FORCEINLINE __forceinline
	#define TNGINE_DEBUGBREAK() __debugbreak()
#elif defined(__clang__)
	#define TNGINE_COMPILER_CLANG
	#define TNGINE_FORCEINLINE inline __attribute__((always_inline))
	#define TNGINE_DEBUGBREAK() __builtin_debugtrap()
#elif defined(__GNUC__)
	#define TNGINE_COMPILER_GCC
	#define TNGINE_FORCEINLINE inline __attribute__((always_inline))
	#define TNGINE_DEBUGBREAK() __builtin_trap()
#else
	#define TNGINE_FORCEINLINE inline
	#define TNGINE_DEBUGBREAK() ((void)0)
#endif
/*--------------------------------------*/

/*--------------Build type--------------*/
// TNGINE_DEBUG is set by CMake for Debug configurations.
// Fallback for IDE builds that bypass CMake defines.
#if !defined(TNGINE_DEBUG) && (defined(_DEBUG) || (!defined(NDEBUG) && !defined(_MSC_VER)))
	#define TNGINE_DEBUG
#endif

#if defined(TNGINE_DEBUG)
	#ifndef TNGINE_ENABLE_ASSERTS
		#define TNGINE_ENABLE_ASSERTS
	#endif
#endif
/*--------------------------------------*/

/*-------------Windowing API------------*/
#ifndef TNGINE_WINDOW_SDL
	#define TNGINE_WINDOW_GLFW
#endif
/*--------------------------------------*/
