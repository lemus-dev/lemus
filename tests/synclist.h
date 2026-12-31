// SYNC's button on the machines that play stored patterns from MIDI notes, and the list it opens (host/SyncList.h), as the mouse
// uses them. For their plugintests.
#pragma once

#include "host/SyncList.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <string>
#include <vector>

namespace lemus::test {

// A click at a point of the view, on whatever is there: the list covers the panel while it is open.
inline void clickOn(juce::Component &view, juce::Point<float> at)
{
	view.setVisible(true); // (it has no window here)
	auto *there = view.getComponentAt(at);
	auto &to = there != nullptr ? *there : view;
	const auto p = to.getLocalPoint(&view, at);
	const auto now = juce::Time::getCurrentTime();
	const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &to, &to, now, p,
	                         now, 1, false);
	to.mouseDown(e);
	to.mouseUp(e);
}
// The list, if it is open.
inline panel::SyncList *syncList(juce::Component &view)
{
	for (auto *c : view.getChildren())
		if (auto *list = dynamic_cast<panel::SyncList *>(c))
			return list;
	return nullptr;
}
// Clicks the button, then the list's line `setting` ("PATTERN"). False if there is no list, or no such line in it.
inline bool pickSync(juce::Component &view, juce::Point<float> button, const juce::String &setting)
{
	clickOn(view, button);
	auto *list = syncList(view);
	if (list == nullptr)
		return false;
	for (int i = 0; i < int(list->lines().size()); ++i)
		if (list->lines()[size_t(i)].text == setting) {
			clickOn(view, list->area(i).getCentre());
			return true;
		}
	list->close();
	return false;
}

// The list has just these settings, and picking one from any other goes straight there. Leaves SYNC off.
template <class Check>
void syncListChecks(juce::AudioProcessor &p, juce::Component &view, juce::Point<float> button, const juce::StringArray &settings, const Check &check)
{
	juce::AudioProcessorParameter *host = nullptr, *patterns = nullptr, *step = nullptr;
	for (auto *q : p.getParameters())
		if (auto *id = dynamic_cast<juce::AudioProcessorParameterWithID *>(q)) {
			host = id->paramID == "sync" ? q : host;
			patterns = id->paramID == "patterns" ? q : patterns;
			step = q->getName(100) == "Sync Clock" ? q : step;
		}
	if (host == nullptr || patterns == nullptr) {
		check(false, "SYNC's two parameters are there");
		return;
	}
	const auto is = [&] {
		return patterns->getValue() >= 0.5f ? juce::String("PATTERN") : host->getValue() < 0.5f ? juce::String("OFF") : "HOST" + (step != nullptr ? " " + step->getCurrentValueAsText() : juce::String());
	};
	struct Watch final : juce::AudioProcessorParameter::Listener {
		std::function<void()> changed;
		void parameterValueChanged(int, float) override { changed(); }
		void parameterGestureChanged(int, bool) override {}
	} watch;
	juce::StringArray passed;
	watch.changed = [&] { passed.add(is()); };
	const auto watched = {host, patterns, step};
	for (auto *q : watched)
		if (q != nullptr)
			q->addListener(&watch);
	const auto values = [&] {
		std::vector<float> v;
		for (auto *q : p.getParameters())
			v.push_back(q->getValue());
		return v;
	};

	bool listed = true, picked = true, straight = true;
	for (const auto &from : settings)
		for (const auto &to : settings) {
			picked &= pickSync(view, button, from) && is() == from;
			passed.clear();
			const auto was = values();
			clickOn(view, button);
			juce::StringArray lines, on;
			if (auto *list = syncList(view))
				for (int i = 0; i < int(list->lines().size()); ++i) {
					const auto &l = list->lines()[size_t(i)];
					lines.add(l.text);
					if (l.on)
						on.add(l.text);
					listed &= view.getLocalBounds().toFloat().contains(list->area(i));
				}
			listed &= lines == settings && on == juce::StringArray(from) && values() == was;
			if (auto *list = syncList(view))
				list->close();
			picked &= pickSync(view, button, to) && is() == to && syncList(view) == nullptr;
			for (const auto &s : passed)
				straight &= s == from || s == to;
		}
	check(listed, ("SYNC's button opens a list, as it is set ticked: " + settings.joinIntoString(", ")).toRawUTF8());
	check(picked, "a click on one sets it and closes the list");
	check(straight, "from any to any other, never by way of a third");
	bool off = true; // (a slot of the Lemus plugin takes any value: half way is on)
	for (auto *q : {host, patterns}) {
		q->setValueNotifyingHost(0.5f);
		off &= is() != "OFF" && pickSync(view, button, "OFF") && is() == "OFF";
	}
	check(off, "OFF turns off what the DAW set half way");

	bool closes = pickSync(view, button, settings[1]);
	const auto was = values();
	const auto opens = [&] {
		clickOn(view, button);
		return syncList(view) != nullptr;
	};
	closes &= opens();
	clickOn(view, view.getLocalBounds().toFloat().getCentre()); // on the panel
	closes &= syncList(view) == nullptr && opens();
	clickOn(view, button);
	closes &= syncList(view) == nullptr && opens();
	if (auto *list = syncList(view)) {
		closes &= !list->keyPressed(juce::KeyPress('a'), &view) && syncList(view) != nullptr;
		closes &= list->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey), &view);
	}
	juce::Component toolbar; // (outside the panel)
	closes &= syncList(view) == nullptr && opens();
	if (auto *list = syncList(view)) {
		list->clicked(&view);
		closes &= syncList(view) != nullptr;
		list->clicked(&toolbar);
	}
	check(closes && syncList(view) == nullptr && values() == was, "a click beside it, on the button again or outside the panel, or Escape closes it and changes nothing");
	for (auto *q : watched)
		if (q != nullptr)
			q->removeListener(&watch);
	pickSync(view, button, "OFF");
}

} // namespace lemus::test
