// MIDI a machine holds back until it is due. juce::MidiBuffer looks for an event's place from its first
// one, and a buffer whose times count from the block's start is written again every block: a burst held
// over many short blocks cost time that grew with its square. Here an event costs its own bytes, however
// many wait, in memory taken once.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace lemus {

// An event no earlier than any in `to`, after them all (as MidiBuffer lays them out).
inline void appendMidi(juce::MidiBuffer &to, const uint8_t *bytes, int size, int at)
{
	const int32_t when = at;
	const uint16_t length = uint16_t(size);
	to.data.addArray(reinterpret_cast<const uint8_t *>(&when), int(sizeof when));
	to.data.addArray(reinterpret_cast<const uint8_t *>(&length), int(sizeof length));
	to.data.addArray(bytes, size);
}

// A ring of events at absolute samples, in the order they are due.
class HeldMidi
{
public:
	void prepare() // takes the memory
	{
		m_ring.resize(kSize);
		m_event.resize(1 << 16); // the longest a MidiBuffer holds
		clear();
	}
	void clear() { m_in = m_out = 0; }
	bool empty() const { return m_in == m_out; }
	int64_t due() const { return next().due; }
	// False: no room, the event is lost.
	bool push(int64_t due, const uint8_t *bytes, int size)
	{
		const Head h{due, size};
		if (size > int(m_event.size()) || size_t(m_in - m_out) + sizeof h + size_t(size) > m_ring.size())
			return false;
		put(reinterpret_cast<const uint8_t *>(&h), sizeof h);
		put(bytes, size_t(size));
		return true;
	}
	// The next event to the end of `to`, at sample `at`.
	void pop(juce::MidiBuffer &to, int at)
	{
		const Head h = next();
		get(m_out + sizeof h, m_event.data(), size_t(h.size));
		appendMidi(to, m_event.data(), int(h.size), at);
		m_out += sizeof h + size_t(h.size);
	}

private:
	static constexpr size_t kSize = 1 << 19; // what a MidiBuffer of 128 KB holds, its heads 6 bytes and these 16
	struct Head {
		int64_t due, size;
	};
	Head next() const
	{
		Head h;
		get(m_out, reinterpret_cast<uint8_t *>(&h), sizeof h);
		return h;
	}
	void put(const uint8_t *from, size_t n)
	{
		const size_t at = size_t(m_in % kSize), first = std::min(n, kSize - at);
		std::memcpy(m_ring.data() + at, from, first);
		std::memcpy(m_ring.data(), from + first, n - first);
		m_in += n;
	}
	void get(uint64_t where, uint8_t *to, size_t n) const
	{
		const size_t at = size_t(where % kSize), first = std::min(n, kSize - at);
		std::memcpy(to, m_ring.data() + at, first);
		std::memcpy(to + first, m_ring.data(), n - first);
	}

	std::vector<uint8_t> m_ring, m_event;
	uint64_t m_in = 0, m_out = 0; // bytes ever put in, taken out
};

} // namespace lemus
