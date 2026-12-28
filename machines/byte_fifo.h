// Bytes waiting on a unit's MIDI IN, or samples between two rates: first in, first out. Its room is taken
// when it is made and kept: a std::deque takes and gives back a block as they pass through, on the audio
// thread (tests/plugin.cpp, testAudioThreadMemory); the Mac's keeps a spare one, Linux's and Windows' don't.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace lemus {

template <typename T, size_t Room> class Fifo {
public:
	static constexpr size_t kRoom = Room;

	Fifo() { m_buf.reserve(kRoom + kRoom / 4); }
	Fifo(const Fifo &o) : Fifo() { m_buf.assign(o.begin(), o.end()); }
	Fifo &operator=(const Fifo &o)
	{
		if (this != &o) {
			m_buf.assign(o.begin(), o.end());
			m_head = 0;
		}
		return *this;
	}

	bool empty() const { return m_head == m_buf.size(); }
	size_t size() const { return m_buf.size() - m_head; }
	T front() const { return m_buf[m_head]; }
	const T *begin() const { return m_buf.data() + m_head; }
	const T *end() const { return m_buf.data() + m_buf.size(); }
	void push_back(T b)
	{
		// Full: the read part goes, and nothing grows while no more than kRoom wait. The quarter more keeps it
		// cheap with nearly kRoom waiting: they move once in kRoom / 4, not for every one that comes.
		if (m_buf.size() == m_buf.capacity() && m_head >= m_buf.capacity() / 5) {
			m_buf.erase(m_buf.begin(), m_buf.begin() + std::ptrdiff_t(m_head));
			m_head = 0;
		}
		m_buf.push_back(b);
	}
	void append(const T *from, size_t n)
	{
		for (size_t i = 0; i < n; ++i)
			push_back(from[i]);
	}
	void pop_front()
	{
		if (++m_head == m_buf.size())
			clear();
	}
	void assign(size_t n, T value)
	{
		m_buf.assign(n, value);
		m_head = 0;
	}
	void clear()
	{
		m_buf.clear();
		m_head = 0;
	}

private:
	std::vector<T> m_buf;
	size_t m_head = 0;
};

using ByteFifo = Fifo<uint8_t, 65536>; // the longest message a JUCE MidiBuffer holds
using SampleFifo = Fifo<float, 16384>; // a resampler's latency and a block's few extra

} // namespace lemus
