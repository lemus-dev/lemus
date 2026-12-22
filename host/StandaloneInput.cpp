#include "StandaloneInput.h"
#include "LemusProcessor.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
// after the modules it uses, which it doesn't include itself
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace lemus {

class StandaloneInput::Impl final : private juce::ChangeListener {
public:
	Impl(LemusProcessor &proc, juce::StandalonePluginHolder &app) : m_proc(proc), m_app(app) { m_app.deviceManager.addChangeListener(this); }
	~Impl() override
	{
		m_app.deviceManager.removeChangeListener(this);
		setMachine(nullptr);
	}

	void setMachine(juce::AudioProcessor *machine)
	{
		if (m_user != nullptr)
			m_user->connectStandaloneInput(nullptr);
		m_user = dynamic_cast<StandaloneInputUser *>(machine);
		if (m_user == nullptr || m_proc.getBusCount(true) == 0) {
			m_user = nullptr;
			return;
		}
		m_user->connectStandaloneInput([this](bool on) { change(on); });
		follow();
	}

private:
	// The device changed: from the switch, from Options, or unplugged.
	void changeListenerCallback(juce::ChangeBroadcaster *) override
	{
		if (m_user != nullptr)
			follow();
	}

	bool deviceHasInput() const
	{
		const auto *device = m_app.deviceManager.getCurrentAudioDevice();
		return device != nullptr && !device->getActiveInputChannels().isZero();
	}

	// The cable follows the device: the bus on and JUCE's own input mute off while an input is open.
	void follow(juce::String error = {})
	{
		const bool on = deviceHasInput();
		if (auto *bus = m_proc.getBus(true, 0); bus->isEnabled() != on) {
			m_app.stopPlaying(); // the player lays its channels out when it takes the processor
			{
				const juce::ScopedLock sl(m_proc.getCallbackLock());
				bus->enable(on);
			}
			m_app.startPlaying();
		}
		m_app.getMuteInputValue().setValue(!on);
		if (on)
			m_lastInput = m_app.deviceManager.getAudioDeviceSetup().inputDeviceName;
		m_user->standaloneInputChanged(on, std::move(error));
	}

	void change(bool on)
	{
		auto &devices = m_app.deviceManager;
		const auto before = devices.getAudioDeviceSetup();
		auto setup = before;
		auto *type = devices.getCurrentDeviceTypeObject();
		if (type == nullptr || on == deviceHasInput())
			return;
		setup.useDefaultInputChannels = false;
		setup.inputChannels.clear();
		if (on) {
			setup.inputChannels.setRange(0, 2, true);
			if (type->hasSeparateInputsAndOutputs()) {
				const auto names = type->getDeviceNames(true);
				if (names.isEmpty())
					return follow("no audio input device found");
				setup.inputDeviceName = names.contains(m_lastInput) ? m_lastInput : names[juce::jmax(0, type->getDefaultDeviceIndex(true))];
			} else
				setup.inputDeviceName = setup.outputDeviceName;
		} else if (type->hasSeparateInputsAndOutputs())
			setup.inputDeviceName.clear();
		juce::String error = devices.setAudioDeviceSetup(setup, true);
		if (error.isNotEmpty())
			devices.setAudioDeviceSetup(before, true); // the sound goes on as it was
		else if (on && !deviceHasInput())
			error = "the audio device has no input";
		follow(error.isEmpty() ? error : error.upToFirstOccurrenceOf("\n", false, false));
	}

	LemusProcessor &m_proc;
	juce::StandalonePluginHolder &m_app;
	StandaloneInputUser *m_user = nullptr;
	juce::String m_lastInput;
};

StandaloneInput::StandaloneInput(LemusProcessor &proc)
{
	if (juce::JUCEApplicationBase::isStandaloneApp() && proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
		if (auto *app = juce::StandalonePluginHolder::getInstance())
			m_impl = std::make_unique<Impl>(proc, *app);
}

StandaloneInput::~StandaloneInput() = default;

void StandaloneInput::setMachine(juce::AudioProcessor *machine)
{
	if (m_impl != nullptr)
		m_impl->setMachine(machine);
}

} // namespace lemus
