// The audio input in a machine's standalone app. A DAW routes a side-chain into a machine's input
// jack; the app has no DAW, so the machine's bar has the switch: OFF, no cable in the jack and no
// input device open (no microphone in use), or ON, the audio device's input in the jack. Which
// device is the app's Options menu (Audio/MIDI Settings), and choosing an input there is the same
// as ON: there is one state, whether the audio device has an input open, and the app keeps it with
// its audio settings.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <memory>

class LemusProcessor;

namespace lemus {

// A machine (its processor) whose input the app can switch. Message thread, but for on().
class StandaloneInputUser {
public:
	virtual ~StandaloneInputUser() = default;

	// In the standalone app (false in a DAW, where the DAW routes the side-chain).
	bool standalone() const { return m_switch != nullptr; }
	bool standaloneInputOn() const { return m_on.load(std::memory_order_relaxed); }
	void setStandaloneInput(bool on)
	{
		if (m_switch != nullptr)
			m_switch(on);
	}
	// Why it couldn't be switched on (no input device), or empty.
	const juce::String &standaloneInputError() const { return m_error; }

	// The host's side (and the tests').
	void connectStandaloneInput(std::function<void(bool)> change) { m_switch = std::move(change); }
	void standaloneInputChanged(bool on, juce::String error = {})
	{
		m_on.store(on, std::memory_order_relaxed);
		m_error = std::move(error);
	}

private:
	std::function<void(bool)> m_switch;
	std::atomic<bool> m_on{false};
	juce::String m_error;
};

// The host's side: lives with the editor (the app's window), and does nothing in a DAW or for a
// machine that isn't a StandaloneInputUser.
class StandaloneInput {
public:
	explicit StandaloneInput(LemusProcessor &);
	~StandaloneInput();
	void setMachine(juce::AudioProcessor *machine); // the loaded machine, or nullptr

private:
	class Impl;
	std::unique_ptr<Impl> m_impl;
};

} // namespace lemus
