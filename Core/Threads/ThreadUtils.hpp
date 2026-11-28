#ifndef THREAD_UTILS_H__INCLUDED
#define THREAD_UTILS_H__INCLUDED

#include "../PrimitivesTypes.h"
#include "../define.h"

#include <string>

namespace TNgine
{
    namespace ThreadUtils
    {
        uint32 GetHardwareThreadCount();

        // Names the calling thread (visible in debuggers / profilers).
        void SetCurrentThreadName(const std::string& name);
    }
}

#endif //!THREAD_UTILS_H__INCLUDED
