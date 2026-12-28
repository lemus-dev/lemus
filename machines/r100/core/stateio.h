// The board's state as bytes, field by field in a fixed order, for a session load that carries on
// where the unit was (a plugin load is warm, not a power-on). One function per class, used both
// ways: saving appends, loading reads (and fails cleanly on a short or foreign blob).
#ifndef LEMUS_R100_STATEIO_H
#define LEMUS_R100_STATEIO_H

#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

namespace r100 {

class StateIo
{
public:
	explicit StateIo(std::vector<uint8_t> &out) : m_out(&out) {}
	StateIo(const uint8_t *in, size_t size) : m_in(in), m_size(size) {}

	bool saving() const { return m_out != nullptr; }
	void fail() { m_ok = false; }
	bool ok() const { return m_ok && (saving() || m_pos == m_size); }

	void bytes(void *p, size_t n)
	{
		if (m_out)
		{
			const auto *b = static_cast<const uint8_t *>(p);
			m_out->insert(m_out->end(), b, b + n);
		}
		else if (m_ok && m_pos + n <= m_size)
		{
			std::memcpy(p, m_in + m_pos, n);
			m_pos += n;
		}
		else
			m_ok = false;
	}
	void skip(size_t n) // (loading)
	{
		m_ok = m_ok && n <= m_size - m_pos;
		m_pos += m_ok ? n : 0;
	}
	// A damaged state: a number that isn't one, or is past all sense, fails it; a flag is true or false.
	template <class T> void io(T &v)
	{
		static_assert(std::is_trivially_copyable<T>::value, "plain data only");
		using Each = std::remove_all_extents_t<T>;
		if constexpr (std::is_same_v<T, bool>)
		{
			uint8_t b = v ? 1 : 0;
			bytes(&b, 1);
			if (!saving())
				v = b != 0;
		}
		else
			bytes(&v, sizeof(T));
		if constexpr (std::is_floating_point_v<Each>)
			for (const Each *x = reinterpret_cast<const Each *>(&v), *end = x + sizeof(T) / sizeof(Each); x != end; ++x)
				m_ok = m_ok && std::fabs(*x) < Each(1e15);
	}
	template <class T, size_t N> void io(std::array<T, N> &a)
	{
		for (auto &x : a)
			io(x);
	}
	template <class... T> void all(T &...v) { (io(v), ...); }
	void vec(std::vector<uint8_t> &v)
	{
		uint32_t n = uint32_t(v.size());
		io(n);
		if (!saving())
		{
			if (!m_ok || n > m_size - m_pos)
			{
				m_ok = false;
				return;
			}
			v.resize(n);
		}
		bytes(v.data(), n);
	}

private:
	std::vector<uint8_t> *m_out = nullptr;
	const uint8_t *m_in = nullptr;
	size_t m_size = 0, m_pos = 0;
	bool m_ok = true;
};

} // namespace r100

#endif
