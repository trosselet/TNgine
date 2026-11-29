#include "MemoryHandle.h"

TNgine::FileSystem::MemoryHandle::MemoryHandle(const DynArray<byte>& data) : FileHandle(), m_Buffer(data), m_Position(0), m_IsOpen(true)
{
}

TNgine::FileSystem::MemoryHandle::~MemoryHandle()
{
	Close();
}

uint64 TNgine::FileSystem::MemoryHandle::Read(void* buffer, uint64 size)
{
	if (size == 0 || buffer == nullptr || m_Position >= m_Buffer.Size() || !m_IsOpen)
	{
		return 0;
	}

	const uint64 bytesRead = std::min(size, m_Buffer.Size() - m_Position);
	memcpy(buffer, m_Buffer.Data() + m_Position, bytesRead);
	m_Position += bytesRead;

	// Bytes actually read (it used to return the bytes left after the read, so full reads looked failed).
	return bytesRead;
}

uint64 TNgine::FileSystem::MemoryHandle::Write(const void* buffer, uint64 size)
{
	if (size == 0 || buffer == nullptr || !m_IsOpen)
	{
		return 0;
	}

	uint64 requiredSize = m_Position + size;

	if (requiredSize > m_Buffer.Size())
	{
		m_Buffer.Resize(requiredSize);
	}

	memcpy(m_Buffer.Data() + m_Position, buffer, size);

	m_Position += size;

	return size;
}

void TNgine::FileSystem::MemoryHandle::Seek(int64 position, SeekMode seekMode)
{
	if (!m_IsOpen)
	{
		return;
	}

	// Offset from the reference point first, then clamp to the buffer (negative offsets from
	// Current / End are valid: Seek(-4, End) reads the last 4 bytes).
	int64 base = 0;
	switch (seekMode)
	{
	case SeekMode::Begin:   base = 0; break;
	case SeekMode::Current: base = static_cast<int64>(m_Position); break;
	case SeekMode::End:     base = static_cast<int64>(m_Buffer.Size()); break;
	}

	m_Position = static_cast<uint64>(std::clamp<int64>(base + position, 0, static_cast<int64>(m_Buffer.Size())));
}

uint64 TNgine::FileSystem::MemoryHandle::Tell()
{
	return m_Position;
}

uint64 TNgine::FileSystem::MemoryHandle::Size()
{
	return m_Buffer.Size();
}

void TNgine::FileSystem::MemoryHandle::Flush()
{ 
}

bool TNgine::FileSystem::MemoryHandle::IsOpen() const
{
	return m_IsOpen;
} 

void TNgine::FileSystem::MemoryHandle::Close()
{
	m_IsOpen = false;
} 