#ifndef RHI_RESOURCE_H__INCLUDED
#define RHI_RESOURCE_H__INCLUDED

#include <string>
#include <Core/PrimitivesTypes.h>

namespace TNgine
{
	class RHIResource
	{
	public:

		virtual ~RHIResource() = default;

		RHIResource() = default;
		RHIResource(const RHIResource&) = delete;
		RHIResource& operator=(const RHIResource&) = delete;

		const std::string& GetDebugName() const
		{
			return m_DebugName;
		}

	protected:
		std::string m_DebugName;
	};
}

#endif // !RHI_RESOURCE_H__INCLUDED
