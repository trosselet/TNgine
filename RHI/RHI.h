#ifndef RHI_H__INCLUDED
#define RHI_H__INCLUDED

// Umbrella header for the Rendering Hardware Interface.
// Game / renderer code only ever talks to these abstract types; the concrete
// backend (Vulkan, D3D12, OpenGL, ...) is chosen at runtime.

#include "RHITypes.h"
#include "RHIEnums.h"
#include "RHIFormats.h"
#include "RHIResource.h"
#include "Core/RHICapabilities.h"
#include "Core/RHIDevice.h"
#include "Resources/RHIBuffer.h"
#include "Resources/RHITexture.h"
#include "Resources/RHIShader.h"
#include "Resources/RHISampler.h"
#include "Pipeline/RHIPipeline.h"
#include "Commands/RHICommandList.h"

#endif // !RHI_H__INCLUDED
