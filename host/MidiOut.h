// What a unit sends from its MIDI OUT, byte by byte as its UART sends it, made into the host's MIDI
// events: whole messages, a message or SysEx still being sent kept for the next block.
//
// - A real-time byte (F8-FF) goes out on its own as it comes, wherever it lands: inside a note, inside
//   a SysEx. It never ends up in either.
// - Running status is kept for channel messages; system common messages cancel it.
// - A SysEx goes out whole, F0 to F7, up to kMaxSysex bytes. A longer one is dropped to its end.
// - A message cut short by another status byte is dropped, as a receiver would.
// Nothing here allocates: the room for the longest SysEx is taken when it is made.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace lemus {

class MidiOut {
public:
	// What a juce::MidiBuffer takes at most: it keeps an event's size in 16 bits.
	static constexpr size_t kMaxSysex = 65535;

	// The unit's clock, start, stop and other system messages (F1-F6, F8-FF): sent on, or left out (a
	// machine whose sequencer follows the host: the host has its own transport).
	enum class Transport { Send, LeaveOut };

	void add(const uint8_t *bytes, size_t count, juce::MidiBuffer &midi, int sample = 0, Transport transport = Transport::Send)
	{
		for (size_t i = 0; i < count; ++i)
			add(bytes[i], midi, sample, transport);
	}

	void add(uint8_t b, juce::MidiBuffer &midi, int sample = 0, Transport transport = Transport::Send)
	{
		const bool send = transport == Transport::Send;
		if (b >= 0xf8) {
			if (send)
				midi.addEvent(&b, 1, sample);
			return;
		}
		if (b >= 0x80) {
			const bool ended = m_inSysex && b == 0xf7;
			if (ended && m_length < kMaxSysex) { // (one that filled the room without its F7 is too long)
				m_sysex[m_length++] = b;
				midi.addEvent(m_sysex.get(), int(m_length), sample);
			}
			m_inSysex = b == 0xf0;
			m_length = m_count = 0;
			m_status = b < 0xf4 && !m_inSysex ? b : 0; // F4, F5: undefined; a lone F7: nothing
			if (m_inSysex)
				m_sysex[m_length++] = b;
			else if (b == 0xf6 && send) // tune request: no data
				midi.addEvent(&b, 1, sample);
			return;
		}
		if (m_inSysex) {
			if (m_length < kMaxSysex)
				m_sysex[m_length++] = b;
			return;
		}
		if (m_status == 0)
			return; // data with no status
		m_data[m_count++] = b;
		const int length = juce::MidiMessage::getMessageLengthFromFirstByte(m_status);
		if (m_count < length - 1)
			return;
		const uint8_t message[3] = {m_status, m_data[0], m_data[1]};
		if (m_status < 0xf0 || send)
			midi.addEvent(message, length, sample);
		m_count = 0;
		if (m_status >= 0xf0)
			m_status = 0; // system common: no running status
	}

	// Power off, or another board: what was half sent is gone.
	void reset()
	{
		m_status = 0;
		m_count = 0;
		m_inSysex = false;
		m_length = 0;
	}

private:
	std::unique_ptr<uint8_t[]> m_sysex{new uint8_t[kMaxSysex]};
	size_t m_length = 0; // of the SysEx so far; kMaxSysex: full
	bool m_inSysex = false;
	uint8_t m_status = 0, m_data[2]{};
	int m_count = 0;
};

} // namespace lemus
