// Lemus A/B: plays a scene (tools/host/README.md) through all its sources at once, in sync and
// looping, and lets you hear one at a time: Space switches, 1-9 pick, Return plays and stops.
// Every source plays from one loop of it rendered offline when the scene loads. A plugin's loop is
// stored, so the scene opens the next time without loading the plugin; it renders again only when
// the scene, what the scene names (its template, MIDI, input and state files) or the installed
// plugin has changed (see "a source's loop" below). Edit loads a source's plugin and plays it from
// there, so it can be changed while it plays; Match levels (L) then measures it again.
// Sources are level-matched from their loops, switching crossfades over 5 ms, and blind mode hides
// which is which until you reveal it. Every scene has its own number, across all machines and kept
// for good (SceneIds): "scene 214, B" names a clip and a source. The spectrum (Spectrum.h) shows
// what is playing against the reference (hidden in blind mode until Reveal); Left/Right stop and
// step it through the loop a frame at a time.
// Dual mode (D) plays two at once, one in each ear, each in mono: the selected source left, another
// right; Space swaps them.
// The waveform shows the whole scene: the reference filled, the source heard over it as a line.
// Drag across it to loop a part, drag the part's ends to change them and the part itself to move
// it (playing on from the same place in it), click in the part to play from there. The spectrum
// does the same for a band: drag across it to hear only that band (every source, so switching
// compares the band), drag its edges, or the band itself to move it. Double-click either, or Esc,
// for all of it again. Output (top right) picks the device: the system's (followed when it
// changes) or one by name, kept for next time.
// One app, one window. The machines are listed down the left, newest first (a scene or clip
// changed, or a session opened one of its sets). A machine's scenes are one list beside them: each
// set (a folder of scenes, a "test" in the commands) under its header, the sets newest first, a
// set's scenes in the folder's natural sort order; click one, Up/Down, or type to filter. A scene
// opened while the app runs, from any session's build, goes to its folder's set, or a new one. The
// sets come back after a restart.
//
//   open -a "Lemus AB.app" /abs/SCENE.json            add the scene's folder as a test (or go to it)
//   open -a "Lemus AB.app" --args --reload [/abs/PATH] list the test again, load the scene shown again
//   open -a "Lemus AB.app" --args --remove /abs/PATH   take the test off the list
//   Lemus AB.app/Contents/MacOS/Lemus AB --which N     print scene N's file
//   Lemus AB.app/Contents/MacOS/Lemus AB --render PATH [...] [--again] [--rate HZ]
//                                                     render the loops that are missing or out of date
//                                                     (--again: all), in its own process, and quit
//   (or Lemus AB.app/Contents/MacOS/Lemus AB [ARGS], or drop a scene on the window; PATH is a
//   scene or its folder; without one, --reload is the test shown)
#include "../Player.h"
#include "Spectrum.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <array>
#include <map>
#include <set>
#include <numeric>

using namespace lemus::host;

namespace {

namespace colours {
const juce::Colour background{0xff1b1d21}, panel{0xff232830}, edge{0xff2e343d}, text{0xffe9ecf1},
	dim{0xff9aa4b1}, accent{0xffff8c1a}, accentDim{0xff2a1e12};
}

// A plugin's editor in its own window; closing it hides it.
class EditorWindow final : public juce::DocumentWindow {
public:
	EditorWindow(const juce::String &name, juce::AudioProcessorEditor *editor)
		: DocumentWindow(name, colours::background, DocumentWindow::closeButton)
	{
		setUsingNativeTitleBar(true);
		setContentOwned(editor, true); // deleted with the window, before its plugin
		setVisible(true);
		toFront(true);
	}
	void closeButtonPressed() override { setVisible(false); }
};

// A machine's plugin ("ko-mono-20", or a path to it) -> the machine's folder, from each
// machines/<id>/machine.cmake's lemus_plugin(<id> NAME "..."); none if it isn't one of ours.
juce::File machineOfPlugin(const juce::String &plugin)
{
	static const auto table = [] {
		std::map<juce::String, juce::File> t;
		for (const auto &dir : juce::File(LEMUS_MACHINES_DIR).findChildFiles(juce::File::findDirectories, false)) {
			const auto text = dir.getChildFile("machine.cmake").loadFileAsString();
			const int at = text.indexOf("lemus_plugin(");
			const auto name = at < 0 ? juce::String()
			                         : text.substring(at).fromFirstOccurrenceOf("NAME \"", false, false).upToFirstOccurrenceOf("\"", false, false);
			if (name.isNotEmpty())
				t[name] = dir;
		}
		return t;
	}();
	const auto key = juce::File::isAbsolutePath(plugin) ? juce::File(plugin).getFileNameWithoutExtension() : plugin;
	const auto it = table.find(key);
	return it != table.end() ? it->second : juce::File();
}

// The machines a scene tests: each source's template ("tb303.lemus": machines/tb303), Lemus
// machine or own plugin ("ko-mono-20"), named by its README's first heading ("# E-mu Drumulator
// (em-drums-d)": E-mu Drumulator).
juce::StringArray machinesOf(const juce::File &file, const Templates &templates)
{
	juce::StringArray dirs, names;
	const auto json = juce::JSON::parse(file), list = json.getProperty("sources", {}); // kept: getArray points into them
	if (const auto *sources = list.getArray())
		for (const auto &s : *sources) {
			const auto use = s.getProperty("use", {}).toString();
			const auto it = templates.entries.find(use);
			if (use.isNotEmpty() && it != templates.entries.end())
				dirs.addIfNotAlreadyThere(it->second.second.getParentDirectory().getFullPathName()); // <id>/host
			else if (const auto m = s.getProperty("machine", {}).toString(); m.isNotEmpty())
				dirs.addIfNotAlreadyThere(juce::File(LEMUS_MACHINES_DIR).getChildFile(m).getFullPathName());
			else if (const auto dir = machineOfPlugin(s.getProperty("plugin", {}).toString()); dir != juce::File())
				dirs.addIfNotAlreadyThere(dir.getFullPathName());
		}
	for (const auto &d : dirs) {
		const juce::File dir(d);
		juce::String name = dir.getFileName();
		juce::StringArray lines;
		lines.addLines(dir.getChildFile("README.md").loadFileAsString());
		for (const auto &l : lines)
			if (l.startsWith("# ")) {
				name = l.substring(2).upToFirstOccurrenceOf(" (", false, false).trim();
				break;
			}
		names.addIfNotAlreadyThere(name);
	}
	return names;
}

// Where the app keeps its tests (tests.json), the commands handed to it (inbox/) and the plugins'
// copies (plugins/).
juce::File appDir()
{
	return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Application Support/Lemus AB");
}

// A folder's scenes, in natural order (by file name: 2 before 10).
juce::Array<juce::File> scenesIn(const juce::File &folder)
{
	auto files = folder.findChildFiles(juce::File::findFiles, false, "*.json");
	std::sort(files.begin(), files.end(), [](const juce::File &a, const juce::File &b) { return a.getFileName().compareNatural(b.getFileName()) < 0; });
	return files;
}

// Every scene's number, to name it by: given once, the first time the app sees the scene (a set's
// scenes together, in their order, so they run on), never reused, from 101 (so it can't be taken for
// a list position). Kept in scene-ids.json in the app's folder ({"next": n, "ids": {path: n}}),
// written only by the app itself (not a headless run); a session looks a number up there or with
// --which N. A scene renamed or moved is a new scene.
class SceneIds {
public:
	static SceneIds &get()
	{
		static SceneIds ids;
		return ids;
	}
	void setSaving(bool on) { m_saving = on; }
	int of(const juce::File &f) const
	{
		const auto it = m_ids.find(f.getFullPathName());
		return it != m_ids.end() ? it->second : 0;
	}
	juce::File fileOf(int id) const
	{
		for (const auto &[path, i] : m_ids)
			if (i == id)
				return juce::File(path);
		return {};
	}
	void give(const juce::Array<juce::File> &scenes)
	{
		bool added = false;
		for (const auto &f : scenes)
			if (m_ids.emplace(f.getFullPathName(), m_next).second) {
				++m_next;
				added = true;
			}
		if (added && m_saving)
			save();
	}

private:
	SceneIds()
	{
		const auto json = juce::JSON::parse(file());
		m_next = std::max(101, int(json.getProperty("next", 101)));
		if (const auto *o = json.getProperty("ids", {}).getDynamicObject())
			for (const auto &p : o->getProperties()) {
				m_ids[p.name.toString()] = int(p.value);
				m_next = std::max(m_next, int(p.value) + 1);
			}
	}
	static juce::File file() { return appDir().getChildFile("scene-ids.json"); }
	void save() const
	{
		auto *ids = new juce::DynamicObject();
		for (const auto &[path, i] : m_ids)
			ids->setProperty(path, i);
		auto *o = new juce::DynamicObject();
		o->setProperty("next", m_next);
		o->setProperty("ids", juce::var(ids));
		appDir().createDirectory();
		file().replaceWithText(juce::JSON::toString(juce::var(o)));
	}
	std::map<juce::String, int> m_ids;
	int m_next = 101;
	bool m_saving = false;
};

// One of our plugins (a machine's own, or Lemus) loads from a copy of its bundle, made again
// whenever the installed one changes: macOS hands back a bundle it has already loaded from a path
// (CFBundle, dlopen), so a plugin rebuilt and installed over the old one would play the old binary
// until a restart, and replacing a binary that is loaded can crash the host. Other plugins
// load where they are.
// A plugin bundle's binaries, by time and size: what a rebuild changes.
int64_t bundleStamp(const juce::File &installed)
{
	auto files = installed.getChildFile("Contents/MacOS").findChildFiles(juce::File::findFiles, false);
	files.sort();
	int64_t stamp = 0;
	for (const auto &f : files)
		stamp = stamp * 31 + f.getLastModificationTime().toMilliseconds() * 7 + f.getSize();
	return stamp;
}

juce::String freshCopy(const juce::String &plugin)
{
	if (plugin.isEmpty() || plugin.startsWith("au:"))
		return plugin;
	const auto installed = findPlugin(plugin);
	const auto name = installed.getFileNameWithoutExtension();
	if (!installed.isDirectory() || (machineOfPlugin(name) == juce::File() && name != "Lemus" && name != "Lemus FX"))
		return plugin;
	const int64_t stamp = bundleStamp(installed);
	const auto copy = appDir().getChildFile("plugins").getChildFile(name).getChildFile(juce::String::toHexString(stamp)).getChildFile(installed.getFileName());
	if (!copy.isDirectory()) {
		const auto part = copy.getSiblingFile(installed.getFileName() + ".part");
		part.deleteRecursively();
		copy.getParentDirectory().createDirectory();
		juce::ChildProcess ditto; // keeps the bundle as it is (links, modes, the signature)
		if (!ditto.start(juce::StringArray{"/usr/bin/ditto", installed.getFullPathName(), part.getFullPathName()}) ||
		    !ditto.waitForProcessToFinish(60000) || ditto.getExitCode() != 0 || !part.moveFileTo(copy)) {
			part.deleteRecursively();
			return plugin;
		}
	}
	return copy.getFullPathName();
}

// A scene in the list: its number (SceneIds'), its name to read (its "title", else its file's name
// without the number in front, the recording's id or the dashes), the recording (the id in brackets
// in a source's label: "MS-20 (g6OfcNTvJow)") and the loop's length.
struct SceneRow {
	juce::File path;
	juce::String name, recording, file;
	double seconds = 0;
	int id = 0;
	juce::String detail() const
	{
		return (recording.isNotEmpty() ? recording + "  " : juce::String()) + juce::String(seconds, 1) + " s";
	}
};
SceneRow describeScene(const juce::File &f)
{
	SceneRow row;
	row.path = f;
	row.id = SceneIds::get().of(f);
	row.file = f.getFileNameWithoutExtension();
	const auto json = juce::JSON::parse(f), list = json.getProperty("sources", {});
	if (const auto *sources = list.getArray())
		for (const auto &src : *sources) {
			const auto label = src.getProperty("label", {}).toString();
			const auto id = label.fromLastOccurrenceOf("(", false, false).upToFirstOccurrenceOf(")", false, false);
			if (label.containsChar('(') && id.length() >= 6 && !id.containsAnyOf(" ,:")) {
				row.recording = id;
				break;
			}
		}
	const double bpm = json.getProperty("bpm", 120.0);
	row.seconds = double(json.getProperty("beats", 0.0)) * 60.0 / (bpm > 0 ? bpm : 120.0);
	if (const auto title = json.getProperty("title", {}).toString(); title.isNotEmpty()) {
		row.name = title;
		return row;
	}
	auto s = row.file;
	int digits = 0;
	while (digits < s.length() && juce::CharacterFunctions::isDigit(s[digits]))
		++digits;
	if (digits > 0 && digits < s.length() && s[digits] == '-')
		s = s.substring(digits + 1);
	if (row.recording.isNotEmpty() && s.startsWith(row.recording + "-"))
		s = s.substring(row.recording.length() + 1);
	s = s.trimCharactersAtEnd("-");
	for (int i = 0; i < s.length(); ++i) {
		const bool between = i > 0 && i + 1 < s.length() && juce::CharacterFunctions::isDigit(s[i - 1]) &&
		                     juce::CharacterFunctions::isDigit(s[i + 1]);
		row.name += s[i] == '-' && !between ? juce::juce_wchar(' ') : s[i];
	}
	return row;
}

// ---------------------------------------------------------------------- a source's loop
// Lemus AB plays every source from one loop of it rendered offline: a recording's from its file, a
// plugin's through the plugin, played as a loop (Player::setLoop), at the output's rate and the
// scene's own block size. A plugin's loop is stored (renders/ in the app's folder: a WAV and, beside
// it, what it was made from), so a scene opens without loading its plugins. It is rendered again
// only when what it was made from has changed: the scene's file, the source's template, the MIDI,
// input and state files it names, the installed plugin's binary, the rate. Anything else that
// changes the sound (a ROM in the user's folder, say) needs "Render again" or --render --again.

// The outputs that are heard: the first two (the main pair), not a plugin's individual outputs
// (a drum machine's many outputs, mostly silent, would read the level 11 dB low).
int heard(int outputs) { return std::clamp(outputs, 1, 2); }

// The loop's length in samples.
int64_t loopLength(const Scene &scene) { return std::max<int64_t>(1, int64_t(std::llround(scene.beats * scene.samplesPerBeat()))); }

// One loop through a player (its outputs that are heard), as lemus-render's single pass: from the
// plugin as it was loaded.
void renderLoop(Player &player, const Scene &scene, juce::AudioBuffer<float> &into)
{
	const int64_t length = loopLength(scene);
	juce::AudioBuffer<float> buf(std::max(1, player.numOutputs()), scene.block);
	into.setSize(heard(buf.getNumChannels()), int(length));
	into.clear();
	for (int64_t pos = 0; pos < length; pos += scene.block) {
		juce::AudioBuffer<float> view(buf.getArrayOfWritePointers(), buf.getNumChannels(), 0, int(std::min<int64_t>(scene.block, length - pos)));
		player.process(view, pos);
		for (int c = 0; c < into.getNumChannels(); ++c)
			into.copyFrom(c, int(pos), view, c, 0, view.getNumSamples());
	}
}

// Raise this when Player or Scene change what a scene plays: every stored loop is then made again.
constexpr int kRenderVersion = 1;

// Where source `index` of a scene keeps its loop at a rate: one file a source, written over when it
// is rendered again.
juce::File renderFile(const juce::File &scene, size_t index, double rate)
{
	return appDir().getChildFile("renders").getChildFile(juce::String::toHexString(scene.getFullPathName().hashCode64()) + "-" +
	                                                     juce::String(int(index)) + "-" + juce::String(juce::roundToInt(rate)) + ".wav");
}

// What a plugin source's loop is made from, as one number.
juce::String renderKey(const juce::File &file, size_t index, const Scene &scene, const Source &src, const Templates &templates)
{
	const auto stat = [](const juce::File &f) {
		return f.getFullPathName() + ":" + juce::String(f.getLastModificationTime().toMilliseconds()) + ":" + juce::String(f.getSize()) + "\n";
	};
	juce::String made;
	made << "render " << kRenderVersion << "\n" << file.loadFileAsString() << "\nsource " << int(index) << "\n";
	const auto json = juce::JSON::parse(file), list = json.getProperty("sources", {}); // kept: getArray points into them
	if (const auto *sources = list.getArray(); sources != nullptr && int(index) < sources->size()) {
		const auto use = (*sources)[int(index)].getProperty("use", {}).toString();
		if (const auto it = templates.entries.find(use); use.isNotEmpty() && it != templates.entries.end())
			made << juce::JSON::toString(it->second.first) << "\n" << it->second.second.getFullPathName() << "\n";
	}
	if (json.hasProperty("midi"))
		made << stat(file.getParentDirectory().getChildFile(json["midi"].toString()));
	if (scene.input != juce::File())
		made << stat(scene.input);
	if (src.state != juce::File())
		made << stat(src.state);
	const auto installed = findPlugin(src.plugin);
	made << installed.getFullPathName() << ":" << bundleStamp(installed) << "\n";
	made << juce::String(scene.rate, 3) << " " << loopLength(scene) << " " << scene.block;
	return juce::String::toHexString(made.hashCode64());
}

struct Loop {
	juce::AudioBuffer<float> audio; // the outputs heard, the loop long, before the level match
	juce::StringArray notes;        // the plugin's warnings, or why it didn't load
	bool stored = false;            // from renders/: no plugin was loaded
	bool made = false;              // rendered through its plugin now, and stored
};

// Source `index`'s loop, the scene at the rate and block it is to play at: a plugin's from renders/
// while what it was made from is the same (`again`: whatever is there), else through the plugin,
// loaded for it (ours from a fresh copy) and let go, and stored.
Loop loopOf(juce::AudioPluginFormatManager &formats, const juce::File &file, const Scene &scene, size_t index, const Templates &templates, bool again)
{
	Loop loop;
	Source src = scene.sources[index]; // the player keeps a reference to it
	const bool plugin = src.audio == juce::File();
	const int64_t length = loopLength(scene);
	const auto wav = renderFile(file, index, scene.rate), about = wav.withFileExtension("json");
	const auto key = plugin ? renderKey(file, index, scene, src, templates) : juce::String();
	if (plugin && !again) {
		const auto info = juce::JSON::parse(about), notes = info.getProperty("notes", {});
		if (info.getProperty("key", {}).toString() == key)
			if (auto in = wav.createInputStream()) {
				juce::WavAudioFormat format;
				std::unique_ptr<juce::AudioFormatReader> reader{format.createReaderFor(in.release(), true)};
				if (reader != nullptr && reader->lengthInSamples == length && reader->numChannels >= 1 && reader->numChannels <= 2) {
					loop.audio.setSize(int(reader->numChannels), int(length));
					reader->read(&loop.audio, 0, int(length), 0, true, true);
					if (const auto *list = notes.getArray())
						for (const auto &n : *list)
							loop.notes.add(n.toString());
					loop.stored = true;
					return loop;
				}
			}
	}
	src.plugin = freshCopy(src.plugin);
	{
		Player player(formats, scene, src, false);
		loop.notes.addArray(player.warnings());
		if (player.error().isNotEmpty())
			loop.notes.add(player.error());
		player.setLoop(length); // every held note released before its end, as each pass of a loop was
		renderLoop(player, scene, loop.audio);
		if (!plugin || player.plugin() == nullptr)
			return loop; // a recording, or a plugin that didn't load: nothing to keep
	}
	wav.getParentDirectory().createDirectory();
	const auto part = wav.getSiblingFile(wav.getFileName() + "." + juce::String::toHexString(juce::Random().nextInt()) + ".part");
	about.deleteFile(); // first, so a loop half written is never taken for the one described
	bool written = false;
	{
		juce::WavAudioFormat format;
		std::unique_ptr<juce::OutputStream> stream(part.createOutputStream());
		if (stream != nullptr)
			if (std::unique_ptr<juce::AudioFormatWriter> w{format.createWriterFor(stream.get(), scene.rate, unsigned(loop.audio.getNumChannels()), 32, {}, 0)}) {
				stream.release();
				written = w->writeFromAudioSampleBuffer(loop.audio, 0, loop.audio.getNumSamples());
			}
	}
	if (written && part.moveFileTo(wav)) {
		auto *o = new juce::DynamicObject();
		o->setProperty("key", key);
		o->setProperty("scene", file.getFullPathName());
		o->setProperty("source", src.label);
		juce::Array<juce::var> notes;
		for (const auto &n : loop.notes)
			notes.add(n);
		o->setProperty("notes", notes);
		loop.made = about.replaceWithText(juce::JSON::toString(juce::var(o)));
	} else
		part.deleteFile();
	return loop;
}

// Takes away the stored loops of scenes that are gone (renamed, moved or deleted), and what a
// stopped render left behind.
void pruneRenders()
{
	const auto dir = appDir().getChildFile("renders");
	for (const auto &about : dir.findChildFiles(juce::File::findFiles, false, "*.json")) {
		const auto scene = juce::JSON::parse(about).getProperty("scene", {}).toString();
		if (!juce::File::isAbsolutePath(scene) || !juce::File(scene).existsAsFile()) {
			about.withFileExtension("wav").deleteFile();
			about.deleteFile();
		}
	}
	for (const auto &part : dir.findChildFiles(juce::File::findFiles, false, "*.part"))
		if ((juce::Time::getCurrentTime() - part.getLastModificationTime()).inMinutes() > 60) // not one being written now
			part.deleteFile();
}

class Main final : public juce::Component,
                   public juce::FileDragAndDropTarget,
                   private juce::AudioIODeviceCallback,
                   private juce::Timer {
public:
	Main(juce::AudioDeviceManager &devices, juce::AudioPluginFormatManager &formats) : m_devices(devices), m_formats(formats)
	{
		for (auto *b : {&m_open, &m_play, &m_match, &m_scale, &m_dualButton, &m_blind, &m_reveal}) {
			addAndMakeVisible(*b);
			b->setWantsKeyboardFocus(false);
		}
		m_open.onClick = [this] { choose(); };
		m_play.onClick = [this] { togglePlay(); };
		m_dualButton.onClick = [this] { setDual(!m_dual); };
		m_blind.onClick = [this] { setBlind(!m_isBlind); };
		m_reveal.onClick = [this] { m_revealed = true; refresh(); };
		m_match.onClick = [this] { rematch(); };
		m_scale.onClick = [this] { setWaveDb(!m_waveDb); };
		addAndMakeVisible(m_spectrum);
		m_spectrum.onBand = [this](float low, float high) {
			m_bandLow = low;
			m_bandHigh = high;
		};
		addAndMakeVisible(m_status);
		m_status.setColour(juce::Label::textColourId, colours::dim);
		m_status.setJustificationType(juce::Justification::topLeft);
		setWantsKeyboardFocus(true);
		setSize(860, 660);
		startTimerHz(30);
		refresh();
	}

	~Main() override
	{
		m_devices.removeAudioCallback(this);
		m_editors.clear();
		m_players.clear();
	}

	std::function<void()> onPlay;                     // this test started playing (the others stop)
	std::function<void(const juce::File &)> onOpen;   // Open or a drop: the app finds the scene's test
	std::function<void()> onLoaded;                   // a scene loaded (the list and the saved tests)
	void stop()
	{
		if (m_playing) {
			m_playing = false;
			refresh();
		}
	}
	// For headless checks (--part, --band): a part of the loop (seconds), a band (Hz).
	void loopPart(double from, double to) { setPart(std::llround(from * m_scene.rate), std::llround(to * m_scene.rate)); }
	void hearBand(float low, float high) { setBand(low, high); }
	bool hasScene() const { return m_file != juce::File(); }
	double rate() const { return m_scene.rate; } // the device's when the scene loaded
	bool isPlaying() const { return m_playing; }
	juce::File file() const { return m_next != juce::File() ? m_next : m_file; }
	const juce::StringArray &machines() const { return m_machines; }
	// The scene again: a source whose scene or plugin has changed since its loop was stored renders
	// again (a rebuilt plugin from a new copy).
	void reload()
	{
		if (hasScene())
			load(m_file);
	}

	// Loads a scene: each source's loop, a plugin's from where it is stored unless what it was made
	// from has changed (`again`: every plugin renders now), and plays on if it was playing.
	// A plugin's first moments run the message loop (Player), so clicks and repaints arrive in the
	// middle: the pane has no sources until every loop is here, and a scene asked for meanwhile loads
	// after this one (timerCallback).
	void load(const juce::File file, bool again = false) // by value: a click meanwhile changes the set's scene
	{
		if (m_loading) {
			m_next = file;
			m_nextAgain = again;
			return;
		}
		const juce::ScopedValueSetter<bool> loading(m_loading, true);
		m_next = juce::File();
		const bool wasPlaying = m_playing;
		m_devices.removeAudioCallback(this);
		m_playing = false;
		m_editors.clear();
		m_players.clear();
		m_full.clear();
		m_sourceButtons.clear();
		m_editButtons.clear();
		juce::String error;
		const auto templates = Templates::load(Templates::standardFiles(), error);
		if (error.isEmpty())
			m_scene = Scene::load(file, templates, error);
		m_file = file;
		m_row = describeScene(file);
		m_machines = error.isEmpty() ? machinesOf(file, templates) : juce::StringArray();
		juce::StringArray notes;
		if (error.isNotEmpty()) {
			m_spectrum.prepare(0, m_scene.rate);
			m_status.setText(error, juce::dontSendNotification);
			refresh();
			if (onLoaded && m_next == juce::File())
				onLoaded();
			return;
		}
		// At the device's rate; the block is the scene's own, so a loop renders the same on any device.
		if (auto *dev = m_devices.getCurrentAudioDevice())
			m_scene.rate = dev->getCurrentSampleRate();
		m_scene.block = std::max(32, m_scene.block);
		m_loop = loopLength(m_scene);
		m_partFrom = 0;
		m_partTo = m_loop;
		for (size_t i = 0; i < m_scene.sources.size(); ++i) {
			auto loop = loopOf(m_formats, file, m_scene, i, templates, again);
			for (const auto &note : loop.notes)
				notes.add(m_scene.sources[i].label + ": " + note);
			m_full.push_back(std::move(loop.audio));
		}
		m_players.resize(m_scene.sources.size()); // none loaded: each source plays from its loop
		measure();
		for (size_t i = 0; i < m_players.size(); ++i) {
			auto b = std::make_unique<juce::TextButton>();
			b->setClickingTogglesState(false);
			b->setWantsKeyboardFocus(false);
			b->onClick = [this, i] { select(int(i)); };
			addAndMakeVisible(*b);
			m_sourceButtons.push_back(std::move(b));
			auto e = std::make_unique<juce::TextButton>("edit");
			e->setWantsKeyboardFocus(false);
			e->setEnabled(m_scene.sources[i].audio == juce::File()); // a plugin: loaded when its editor is asked for
			e->onClick = [this, i] { showEditor(int(i)); };
			addAndMakeVisible(*e);
			m_editButtons.push_back(std::move(e));
		}
		// The reference, drawn in the spectrum whichever source plays: the first recording, else the
		// first source.
		m_reference = 0;
		for (size_t i = 0; i < m_scene.sources.size(); ++i)
			if (m_scene.sources[i].audio != juce::File()) {
				m_reference = int(i);
				break;
			}
		m_gainsL.assign(m_players.size(), 0.0f);
		m_gainsR.assign(m_players.size(), 0.0f);
		m_meters = std::vector<std::atomic<float>>(m_players.size());
		m_selected = 0;
		m_right = m_players.size() > 1 ? 1 : 0;
		m_position = 0;
		allocate();
		m_spectrum.prepare(int(m_players.size()), m_scene.rate);
		setBlind(m_isBlind);
		if (wasPlaying) {
			m_restart = true;
			m_playing = true;
		}
		m_devices.addAudioCallback(this);
		// A scene's "about" says what it tests; it never names the sources.
		if (const auto about = juce::JSON::parse(file).getProperty("about", {}).toString(); about.isNotEmpty())
			notes.insert(0, about);
		notes.insert(0, "Space: next (dual: swap ears)   1-" + juce::String(int(m_players.size())) +
		                    ": pick   Return: play/stop   D: dual   B: blind   L: match levels   W: waveform linear/dB\n"
		                    "Up/Down: scene   Shift+Up/Down: set   [ ]: machine   Left/Right: stop, step the spectrum a frame (Shift: a 16th)\n"
		                    "Drag across the waveform: loop a part   Drag across the spectrum: hear a band   "
		                    "Drag their ends, or the part or band itself to move it   Click in the part: play from there   Esc: all\n");
		m_status.setText(notes.joinIntoString("\n"), juce::dontSendNotification);
		refresh();
		resized();
		if (onLoaded && m_next == juce::File())
			onLoaded();
	}

	// Plays two loops into `out` with the audio device detached (so nothing is heard): source 0
	// for the first loop, switching to source 1 halfway through and back at the second loop.
	// Prints the level of each stretch and how many clicks (sample jumps) the switches made.
	void selfTest(const juce::File &out)
	{
		m_devices.removeAudioCallback(this);
		const int n = std::max(32, m_scene.block);
		const int64_t total = 2 * m_loop;
		juce::AudioBuffer<float> rec(2, int(total));
		m_playing = true;
		m_restart = true;
		for (int64_t pos = 0; pos < total; pos += n) {
			if (pos >= m_loop / 2 && pos < m_loop / 2 + n && m_players.size() > 1)
				m_selected = 1;
			if (pos >= m_loop && pos < m_loop + n)
				m_selected = 0;
			const int len = int(std::min<int64_t>(n, total - pos));
			float *ch[2] = {rec.getWritePointer(0, int(pos)), rec.getWritePointer(1, int(pos))};
			audioDeviceIOCallbackWithContext(nullptr, 0, ch, 2, len, {});
			showSpectrum();
			m_spectrum.update();
		}
		m_playing = false;
		auto level = [&](int64_t a, int64_t b) { return juce::Decibels::gainToDecibels(rec.getRMSLevel(0, int(a), int(b - a)), -150.0f); };
		int clicks = 0;
		for (int i = 1; i < rec.getNumSamples(); ++i)
			clicks += std::abs(rec.getSample(0, i) - rec.getSample(0, i - 1)) > 0.5f;
		std::printf("selftest: %s, loop %.2f s; A %.1f dB, B %.1f dB, A again %.1f dB; %d sample jumps > 0.5\n",
		            m_scene.name.toRawUTF8(), double(m_loop) / m_scene.rate, double(level(0, m_loop / 2)),
		            double(level(m_loop / 2, m_loop)), double(level(m_loop, total)), clicks);
		out.deleteFile();
		juce::WavAudioFormat wav;
		std::unique_ptr<juce::OutputStream> stream(out.createOutputStream());
		if (std::unique_ptr<juce::AudioFormatWriter> w{wav.createWriterFor(stream.get(), m_scene.rate, 2, 32, {}, 0)}) {
			stream.release();
			w->writeFromAudioSampleBuffer(rec, 0, rec.getNumSamples());
		}
	}

	bool keyPressed(const juce::KeyPress &k) override
	{
		if (k == juce::KeyPress::spaceKey && !m_players.empty())
			select(m_dual ? m_right.load() : (m_selected + 1) % int(m_players.size()));
		else if (k == juce::KeyPress::returnKey)
			togglePlay();
		else if (k.getTextCharacter() == 'd' || k.getTextCharacter() == 'D')
			setDual(!m_dual);
		else if (k.getTextCharacter() >= '1' && k.getTextCharacter() <= '9') {
			const int i = int(k.getTextCharacter() - '1');
			if (i < int(m_players.size()))
				select(m_isBlind ? m_order[size_t(i)] : i);
		} else if (k.getTextCharacter() == 'b' || k.getTextCharacter() == 'B')
			setBlind(!m_isBlind);
		else if (k.getTextCharacter() == 'l' || k.getTextCharacter() == 'L')
			rematch();
		else if (k.getTextCharacter() == 'w' || k.getTextCharacter() == 'W')
			setWaveDb(!m_waveDb);
		else if (k.getKeyCode() == juce::KeyPress::leftKey || k.getKeyCode() == juce::KeyPress::rightKey) // with Shift too
			stepFrame(k.getKeyCode() == juce::KeyPress::leftKey ? -1 : 1, k.getModifiers().isShiftDown());
		else if (k == juce::KeyPress::escapeKey) {
			setPart(0, m_loop);
			setBand(0, 0);
		} else
			return false;
		return true;
	}

	// The waveform: a press on an end of the part (within 6 px) takes that end; inside the part, the
	// part (a drag moves it, a click plays from there); anywhere else, a drag loops the part dragged
	// across. A double-click: all of it.
	void mouseDown(const juce::MouseEvent &e) override
	{
		m_barDrag = BarDrag::None;
		if (m_players.empty() || !barHit(e.position))
			return;
		const float x0 = xOfSample(m_partFrom.load()), x1 = xOfSample(m_partTo.load());
		m_barAnchor = sampleAt(e.position.x);
		if (isPart() && std::abs(e.position.x - x0) <= 6)
			m_barDrag = BarDrag::From;
		else if (isPart() && std::abs(e.position.x - x1) <= 6)
			m_barDrag = BarDrag::To;
		else if (isPart() && e.position.x > x0 && e.position.x < x1) {
			m_barDrag = BarDrag::Move;
			m_moveFrom = m_partFrom.load();
		} else
			m_barDrag = BarDrag::New;
	}
	void mouseDrag(const juce::MouseEvent &e) override
	{
		const int64_t at = sampleAt(e.position.x), shortest = std::llround(0.05 * m_scene.rate);
		const int64_t from = m_partFrom.load(), to = m_partTo.load();
		if (m_barDrag == BarDrag::From)
			setPart(std::min(at, to - shortest), to);
		else if (m_barDrag == BarDrag::To)
			setPart(from, std::max(at, from + shortest));
		else if (m_barDrag == BarDrag::Move) {
			const int64_t len = to - from;
			const int64_t by = std::llround(double(e.getDistanceFromDragStartX()) / double(barRect().getWidth()) * double(m_loop));
			const int64_t moved = std::clamp<int64_t>(m_moveFrom + by, 0, m_loop - len);
			if (moved != from) {
				m_shift += moved - from; // the audio thread plays on from the same place in the part
				setPart(moved, moved + len);
			}
		} else if (m_barDrag == BarDrag::New && std::abs(e.getDistanceFromDragStartX()) > 3)
			setPart(std::min(at, m_barAnchor), std::max(std::max(at, m_barAnchor), std::min(at, m_barAnchor) + shortest));
	}
	void mouseUp(const juce::MouseEvent &e) override
	{
		if (m_barDrag == BarDrag::Move && !e.mouseWasDraggedSinceMouseDown())
			playFrom(m_barAnchor);
		m_barDrag = BarDrag::None;
	}
	void mouseDoubleClick(const juce::MouseEvent &e) override
	{
		if (!m_players.empty() && barHit(e.position))
			setPart(0, m_loop);
	}
	void mouseMove(const juce::MouseEvent &e) override
	{
		auto cursor = juce::MouseCursor::NormalCursor;
		if (!m_players.empty() && barHit(e.position) && isPart()) {
			const float x0 = xOfSample(m_partFrom.load()), x1 = xOfSample(m_partTo.load());
			if (std::abs(e.position.x - x0) <= 6 || std::abs(e.position.x - x1) <= 6)
				cursor = juce::MouseCursor::LeftRightResizeCursor;
			else if (e.position.x > x0 && e.position.x < x1)
				cursor = juce::MouseCursor::DraggingHandCursor;
		}
		setMouseCursor(cursor);
	}

	bool isInterestedInFileDrag(const juce::StringArray &files) override { return files.size() == 1 && files[0].endsWith(".json"); }
	void filesDropped(const juce::StringArray &files, int, int) override { open(juce::File(files[0])); }

	void paint(juce::Graphics &g) override
	{
		g.fillAll(colours::background);
		// The scene: its number (SceneIds, in the accent), its name, its recording and length.
		juce::AttributedString title;
		title.setJustification(juce::Justification::centredLeft);
		title.setWordWrap(juce::AttributedString::none);
		if (m_row.id > 0)
			title.append(juce::String(m_row.id) + "  ", juce::FontOptions(19.0f, juce::Font::bold), colours::accent);
		title.append(hasScene() ? m_row.name : juce::String("Open or drop a scene"), juce::FontOptions(19.0f, juce::Font::bold), colours::text);
		if (hasScene())
			title.append("    " + m_row.detail(), juce::FontOptions(13.0f), colours::dim);
		title.draw(g, m_title.toFloat());
		if (m_players.empty())
			return;
		// The waveform; the part looped lit, the rest dimmed, a handle at each end; where it plays.
		const auto bar = barRect();
		const int64_t from = m_partFrom.load(), to = m_partTo.load();
		const float x0 = xOfSample(from), x1 = xOfSample(to), xp = xOfSample(m_position.load());
		g.setColour(colours::panel);
		g.fillRoundedRectangle(bar, 3);
		paintWave(g, bar);
		if (isPart()) {
			g.setColour(colours::background.withAlpha(0.65f));
			g.fillRect(bar.withRight(x0));
			g.fillRect(bar.withLeft(x1));
			g.setColour(colours::accent);
			for (float x : {x0, x1}) {
				g.fillRect(juce::Rectangle<float>(x - 1, bar.getY(), 2, bar.getHeight()));
				g.fillRoundedRectangle(juce::Rectangle<float>(x - 4, bar.getY() - 3, 8, 8), 2);
			}
		}
		g.setColour(colours::text);
		g.fillRect(juce::Rectangle<float>(xp - 0.75f, bar.getY(), 1.5f, bar.getHeight()));
		// Seconds under it, a label every 50 px or more.
		const double seconds = double(m_loop) / m_scene.rate, perSecond = bar.getWidth() / std::max(1e-9, seconds);
		double every = 60;
		for (double t : {0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 30.0, 60.0})
			if (t * perSecond >= 50) {
				every = t;
				break;
			}
		g.setFont(juce::FontOptions(11.0f));
		for (int k = 0; k * every <= seconds + 1e-9; ++k) {
			const float x = bar.getX() + float(k * every * perSecond);
			g.setColour(colours::edge);
			g.fillRect(x, bar.getBottom() + 1, 1.0f, 4.0f);
			g.setColour(colours::dim);
			g.drawText(juce::String(k * every, every < 1 ? 1 : 0), juce::Rectangle<float>(x - 25, bar.getBottom() + 5, 50, 13),
			           juce::Justification::centred);
		}
		// Above it: the part looped, and the key.
		auto caption = m_waveCaption;
		g.setFont(juce::FontOptions(12.0f));
		const bool blindNow = m_isBlind && !m_revealed;
		const auto keyEntry = [&](juce::Colour c, const juce::String &name) {
			const int w = juce::GlyphArrangement::getStringWidthInt(g.getCurrentFont(), name) + 2;
			g.setColour(colours::dim);
			g.drawText(name, caption.removeFromRight(w), juce::Justification::centredRight);
			caption.removeFromRight(6);
			g.setColour(c);
			g.fillRect(caption.removeFromRight(14).withSizeKeepingCentre(14, 3));
			caption.removeFromRight(16);
		};
		if (!blindNow && m_selected != m_reference)
			keyEntry(colours::text.withAlpha(0.75f), m_scene.sources[size_t(m_selected.load())].label);
		keyEntry(colours::accent, m_scene.sources[size_t(m_reference)].label);
		g.setColour(colours::dim);
		g.drawText(isPart() ? "looping " + juce::String(double(from) / m_scene.rate, 2) + " to " + juce::String(double(to) / m_scene.rate, 2) +
		                          " s (" + juce::String(double(to - from) / m_scene.rate, 2) + " s)   double-click: all"
		                    : juce::String("drag across the waveform to loop a part"),
		           caption, juce::Justification::centredLeft, true);
		// Level per source (before the switch), under its button.
		for (size_t k = 0; k < m_sourceButtons.size(); ++k) {
			const size_t i = m_isBlind ? size_t(m_order[k]) : k;
			const auto r = m_sourceButtons[k]->getBounds().toFloat().translated(0, 52).withHeight(4);
			const float db = juce::Decibels::gainToDecibels(m_meters[i].load(), -60.0f);
			g.setColour(colours::panel);
			g.fillRoundedRectangle(r, 2);
			g.setColour(colours::dim);
			g.fillRoundedRectangle(r.withWidth(r.getWidth() * (db + 60) / 60), 2);
		}
	}

	void resized() override
	{
		auto r = getLocalBounds().reduced(18, 14);
		m_title = r.removeFromTop(30);
		r.removeFromTop(6);
		auto row = r.removeFromTop(44);
		m_open.setBounds(row.removeFromLeft(90).reduced(0, 4));
		row.removeFromLeft(8);
		m_play.setBounds(row.removeFromLeft(90).reduced(0, 4));
		row.removeFromLeft(8);
		m_match.setBounds(row.removeFromLeft(110).reduced(0, 4));
		row.removeFromLeft(8);
		m_scale.setBounds(row.removeFromLeft(130).reduced(0, 4));
		m_reveal.setBounds(row.removeFromRight(90).reduced(0, 4));
		row.removeFromRight(8);
		m_blind.setBounds(row.removeFromRight(90).reduced(0, 4));
		row.removeFromRight(8);
		m_dualButton.setBounds(row.removeFromRight(90).reduced(0, 4));
		r.removeFromTop(4);
		m_waveCaption = r.removeFromTop(18);
		m_bar = r.removeFromTop(110).toFloat();
		r.removeFromTop(22); // the seconds
		computePeaks();
		auto sources = r.removeFromTop(56);
		const int n = std::max(1, int(m_sourceButtons.size()));
		const int w = (sources.getWidth() - (n - 1) * 12) / n;
		for (size_t i = 0; i < m_sourceButtons.size(); ++i) {
			auto cell = sources.removeFromLeft(w);
			sources.removeFromLeft(12);
			m_editButtons[i]->setBounds(cell.removeFromRight(56).reduced(0, 10));
			cell.removeFromRight(6);
			m_sourceButtons[i]->setBounds(cell);
		}
		r.removeFromTop(16);
		m_status.setBounds(r.removeFromBottom(120));
		r.removeFromBottom(12);
		m_spectrum.setBounds(r);
	}

private:
	void choose()
	{
		m_chooser = std::make_unique<juce::FileChooser>("Open a scene", m_file.exists() ? m_file.getParentDirectory()
		                                                                                : juce::File(LEMUS_MACHINES_DIR), "*.json");
		m_chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
		                       [this](const juce::FileChooser &fc) {
			                       if (fc.getResult().existsAsFile())
				                       open(fc.getResult());
		                       });
	}
	void open(const juce::File &file)
	{
		if (onOpen)
			onOpen(file);
		else
			load(file);
	}

	// Measures the levels again: the sources that play from their plugins (Edit) render a loop as
	// they are now, then all play on from the start of the loop. Blind mode keeps its order.
	void rematch()
	{
		if (m_players.empty())
			return;
		const bool wasPlaying = m_playing;
		m_devices.removeAudioCallback(this);
		m_playing = false;
		for (size_t k = 0; k < m_players.size(); ++k)
			if (auto &p = m_players[k]) {
				p->setRealtime(false);
				p->reset();
				renderLoop(*p, m_scene, m_full[k]);
				p->setRealtime(true);
				p->reset();
			}
		measure();
		m_position = 0;
		if (wasPlaying) {
			m_restart = true;
			m_playing = true;
		}
		m_devices.addAudioCallback(this);
		refresh();
	}

	// From each source's loop: the gain that brings the RMS of what is heard to the sources' mean
	// (on top of the scene's own gainDb), unless the scene says "matchLevels": false; and the loop in
	// mono, for the waveform and for stepping the spectrum.
	void measure()
	{
		m_autoGain.assign(m_full.size(), 1.0f);
		m_renders.assign(m_full.size(), std::vector<float>(size_t(m_loop)));
		std::vector<double> db;
		for (size_t k = 0; k < m_full.size(); ++k) {
			const int channels = m_full[k].getNumChannels(), n = std::min(m_full[k].getNumSamples(), int(m_loop));
			double sum = 0;
			for (int c = 0; c < channels; ++c) {
				const float *x = m_full[k].getReadPointer(c);
				for (int i = 0; i < n; ++i) {
					sum += double(x[i]) * x[i];
					m_renders[k][size_t(i)] += x[i] / float(channels);
				}
			}
			db.push_back(10 * std::log10(sum / double(std::max(1, n * channels)) + 1e-20));
		}
		double mean = 0;
		int live = 0;
		for (double d : db)
			if (d > -150)
				mean += d, ++live;
		mean /= std::max(1, live);
		m_levelText.clear();
		for (size_t i = 0; i < db.size(); ++i) {
			if (!m_scene.matchLevels) { // as rendered: show each source's level instead of a gain
				m_levelText.push_back(db[i] > -150 ? juce::String(db[i], 1) + " dB RMS" : juce::String("silent"));
				continue;
			}
			m_autoGain[i] = db[i] > -150 ? juce::Decibels::decibelsToGain(float(mean - db[i])) : 1.0f;
			m_levelText.push_back(juce::String(mean - db[i] >= 0 ? "+" : "") + juce::String(mean - db[i], 1) + " dB");
		}
		computePeaks();
	}

	// Each source's waveform, from its render after its level match: the lowest and highest sample
	// under each pixel of the waveform, all on one scale (the loudest peak fills it).
	void computePeaks()
	{
		const int w = int(m_bar.getWidth());
		m_peaks.assign(m_renders.size(), {});
		if (w <= 0 || m_loop <= 1)
			return;
		float most = 1e-6f;
		for (size_t i = 0; i < m_renders.size(); ++i) {
			auto &pk = m_peaks[i];
			pk.lo.assign(size_t(w), 0.0f);
			pk.hi.assign(size_t(w), 0.0f);
			const auto &x = m_renders[i];
			const float gain = i < m_autoGain.size() ? m_autoGain[i] : 1.0f;
			for (int c = 0; c < w; ++c) {
				const size_t a = size_t(double(c) * double(m_loop) / w);
				const size_t b = std::min(x.size(), std::max(a + 1, size_t(double(c + 1) * double(m_loop) / w)));
				float lo = 0, hi = 0;
				for (size_t k = a; k < b; ++k) {
					lo = std::min(lo, x[k]);
					hi = std::max(hi, x[k]);
				}
				pk.lo[size_t(c)] = lo * gain;
				pk.hi[size_t(c)] = hi * gain;
				most = std::max({most, -lo * gain, hi * gain});
			}
		}
		for (auto &pk : m_peaks)
			for (size_t c = 0; c < pk.lo.size(); ++c) {
				pk.lo[c] /= most;
				pk.hi[c] /= most;
			}
	}
	// The reference filled, the source heard over it as a line (in blind mode, until Reveal, the
	// reference only: the line would give the sources away).
	void paintWave(juce::Graphics &g, juce::Rectangle<float> r) const
	{
		const int ref = m_reference, heard = m_selected;
		if (ref < 0 || ref >= int(m_peaks.size()) || m_peaks[size_t(ref)].lo.empty())
			return;
		const float mid = r.getCentreY(), half = r.getHeight() * 0.5f - 2;
		// dB: 0 to -60 dB below the loudest peak from the edge to the middle line, so tails show.
		const auto scale = [this](float v) {
			if (!m_waveDb)
				return v;
			const float db = juce::Decibels::gainToDecibels(std::abs(v), -60.0f);
			return std::copysign((db + 60.0f) / 60.0f, v);
		};
		const auto outline = [&](int i) {
			const auto &pk = m_peaks[size_t(i)];
			const int w = int(pk.hi.size());
			juce::Path p;
			p.startNewSubPath(r.getX() + 0.5f, mid - scale(pk.hi[0]) * half);
			for (int c = 1; c < w; ++c)
				p.lineTo(r.getX() + float(c) + 0.5f, mid - scale(pk.hi[size_t(c)]) * half);
			for (int c = w; --c >= 0;)
				p.lineTo(r.getX() + float(c) + 0.5f, mid - scale(pk.lo[size_t(c)]) * half);
			p.closeSubPath();
			return p;
		};
		g.setColour(colours::edge);
		g.fillRect(r.getX(), mid, r.getWidth(), 1.0f);
		const auto refPath = outline(ref);
		g.setColour(colours::accent.withAlpha(0.35f));
		g.fillPath(refPath);
		g.setColour(colours::accent.withAlpha(0.8f));
		g.strokePath(refPath, juce::PathStrokeType(1.0f));
		if (!(m_isBlind && !m_revealed) && heard != ref && heard >= 0 && heard < int(m_peaks.size()) && !m_peaks[size_t(heard)].lo.empty()) {
			g.setColour(colours::text.withAlpha(0.75f));
			g.strokePath(outline(heard), juce::PathStrokeType(1.0f));
		}
	}
	void setWaveDb(bool on)
	{
		m_waveDb = on;
		refresh();
	}
	// Click in the part: play from there (starting, if stopped).
	void playFrom(int64_t at)
	{
		m_seek = at;
		if (!m_playing) {
			if (onPlay)
				onPlay();
			m_restart = true;
			m_playing = true;
			m_spectrum.setCaption({});
			refresh();
		}
	}

	// Stops, then moves the spectrum a frame (1/30 s, as it updates while playing) or a 16th
	// through the loop and shows each source's spectrum there, from the renders matchLevels kept.
	void stepFrame(int by, bool sixteenth)
	{
		if (m_players.empty() || m_renders.size() != m_players.size())
			return;
		m_playing = false;
		const int64_t hop = sixteenth ? std::llround(m_scene.samplesPerBeat() / 4) : std::llround(m_scene.rate / 30);
		const int64_t pos = ((m_position.load() + by * hop) % m_loop + m_loop) % m_loop;
		m_position = pos;
		for (size_t i = 0; i < m_players.size(); ++i)
			m_spectrum.frame(i, m_renders[i], pos, m_autoGain[i]);
		const double sixteenths = double(pos) / (m_scene.samplesPerBeat() / 4);
		m_spectrum.setCaption("frame at " + juce::String(double(pos) / m_scene.rate, 3) + " s, 16th " +
		                      juce::String(int(sixteenths) + 1) + " of " + juce::String(int(std::ceil(m_scene.beats * 4))));
		refresh();
	}

	// The source heard (in dual mode, in the left ear; picking the right one swaps them).
	void select(int i)
	{
		if (m_dual && i == m_right)
			m_right = m_selected.load();
		m_selected = i;
		refresh();
	}

	// Dual mode: the selected source in the left ear, another in the right.
	void setDual(bool on)
	{
		const int n = int(m_players.size());
		if (on && n > 1 && (m_right == m_selected || m_right >= n))
			m_right = (m_selected + 1) % n;
		m_dual = on;
		refresh();
	}

	void togglePlay()
	{
		if (m_players.empty())
			return;
		if (m_playing)
			m_playing = false;
		else {
			if (onPlay)
				onPlay();
			m_restart = true;
			m_playing = true;
			m_spectrum.setCaption({});
		}
		refresh();
	}

	void setBlind(bool on)
	{
		m_isBlind = on;
		m_revealed = false;
		m_order.resize(m_players.size());
		std::iota(m_order.begin(), m_order.end(), 0);
		if (on) {
			juce::Random rng;
			for (size_t i = m_order.size(); i > 1; --i)
				std::swap(m_order[i - 1], m_order[size_t(rng.nextInt(int(i)))]);
		}
		refresh();
	}

	// Source i from its plugin from now on, not from its loop, so that it can be changed while it
	// plays: loaded now (ours from a fresh copy), and every source starts the loop again with it.
	// Until the scene loads again.
	bool goLive(size_t i)
	{
		if (m_loading)
			return false;
		const juce::ScopedValueSetter<bool> loading(m_loading, true); // another scene waits for it, as in load()
		m_devices.removeAudioCallback(this);
		auto &src = m_scene.sources[i];
		src.plugin = freshCopy(src.plugin);
		auto p = std::make_unique<Player>(m_formats, m_scene, src, true);
		const bool ok = p->plugin() != nullptr;
		if (ok) {
			p->setLoop(m_loop); // each pass starts with new key-downs
			m_mix[i].setSize(std::max(2, p->numOutputs()), m_mix[i].getNumSamples());
			m_players[i] = std::move(p);
			m_restart = true;
		} else
			m_status.setText(src.label + ": " + p->error() + "\n" + m_status.getText(), juce::dontSendNotification);
		m_devices.addAudioCallback(this);
		refresh();
		return ok;
	}

	void showEditor(int i)
	{
		if (m_scene.sources[size_t(i)].audio != juce::File() || (m_players[size_t(i)] == nullptr && !goLive(size_t(i))))
			return;
		auto *plugin = m_players[size_t(i)]->plugin();
		if (plugin == nullptr)
			return;
		if (auto *open = plugin->getActiveEditor()) {
			if (auto *w = open->findParentComponentOfClass<EditorWindow>()) {
				w->setVisible(true);
				w->toFront(true);
			}
			return;
		}
		if (auto *editor = plugin->createEditorIfNeeded())
			m_editors.push_back(std::make_unique<EditorWindow>(m_scene.sources[size_t(i)].label, editor));
	}

	void refresh()
	{
		m_play.setButtonText(m_playing ? "Stop" : "Play");
		m_scale.setButtonText(m_waveDb ? "Waveform: dB" : "Waveform: linear");
		m_dualButton.setButtonText(m_dual ? "Dual: on" : "Dual: off");
		m_blind.setButtonText(m_isBlind ? "Blind: on" : "Blind: off");
		m_reveal.setVisible(m_isBlind && !m_revealed);
		for (size_t k = 0; k < m_sourceButtons.size(); ++k) {
			// In blind mode button k plays source m_order[k] and is named by its letter only.
			const int src = m_isBlind ? m_order[k] : int(k);
			const juce::String letter = juce::String::charToString(juce::juce_wchar('A' + int(k)));
			juce::String text = letter;
			if (!m_isBlind || m_revealed)
				text << ": " << m_scene.sources[size_t(src)].label << "  (" << m_levelText[size_t(src)] << ")"
				     << (m_players[size_t(src)] != nullptr ? "  live" : ""); // from its plugin (Edit), not its loop
			if (m_dual && src == m_selected)
				text << "  [left]";
			else if (m_dual && src == m_right)
				text << "  [right]";
			auto &b = *m_sourceButtons[k];
			b.setButtonText(text);
			b.onClick = [this, src] { select(src); };
			const bool on = src == m_selected || (m_dual && src == m_right);
			b.setColour(juce::TextButton::buttonColourId, on ? colours::accentDim : colours::panel);
			b.setColour(juce::TextButton::textColourOffId, on ? colours::accent : colours::text);
			m_editButtons[k]->onClick = [this, src] { showEditor(src); };
			m_editButtons[k]->setVisible(!m_isBlind || m_revealed);
		}
		showSpectrum();
		repaint();
	}

	// The reference and the source playing; in blind mode, until Reveal, nothing: a spectrum would
	// give the sources away.
	void showSpectrum()
	{
		const int heard = m_selected;
		m_spectrum.setVisible(!m_isBlind || m_revealed);
		if (m_players.empty())
			m_spectrum.show(-1, {}, -1, {});
		else
			m_spectrum.show(m_reference, m_scene.sources[size_t(m_reference)].label, heard, m_scene.sources[size_t(heard)].label);
	}

	// ------------------------------------------------------------------ part and band
	juce::Rectangle<float> barRect() const { return m_bar; }
	bool barHit(juce::Point<float> p) const
	{
		const auto bar = barRect();
		return p.y >= bar.getY() - 12 && p.y <= bar.getBottom() + 6 && p.x >= bar.getX() - 8 && p.x <= bar.getRight() + 8;
	}
	float xOfSample(int64_t s) const
	{
		const auto bar = barRect();
		return bar.getX() + bar.getWidth() * float(double(s) / double(m_loop));
	}
	int64_t sampleAt(float x) const
	{
		const auto bar = barRect();
		return std::llround(double(m_loop) * juce::jlimit(0.0, 1.0, double(x - bar.getX()) / double(bar.getWidth())));
	}
	bool isPart() const { return m_partFrom.load() > 0 || m_partTo.load() < m_loop; }
	// The part looped, in samples ([0, m_loop): all of it). Back to all of it, every source starts
	// again from the top.
	void setPart(int64_t from, int64_t to)
	{
		from = std::clamp<int64_t>(from, 0, m_loop);
		to = std::clamp<int64_t>(to, from, m_loop);
		const bool was = isPart();
		m_partFrom = from;
		m_partTo = to;
		if (was && !isPart())
			m_restart = true;
		repaint();
	}
	void setBand(float low, float high)
	{
		m_spectrum.setBand(low, high);
		m_bandLow = low;
		m_bandHigh = high;
	}

	// Source i's loop from pos for len samples into view, faded over 3 ms at the part's ends so the
	// loop doesn't click. All of it starts as it was rendered (a fade would dull a hit on the first
	// beat) and fades at its end only.
	void playRender(size_t i, juce::AudioBuffer<float> &view, int64_t pos, int len, int64_t from, int64_t to) const
	{
		const auto &src = m_full[i];
		const int have = src.getNumChannels();
		const double fade = std::max(1.0, 0.003 * m_scene.rate);
		for (int c = 0; c < view.getNumChannels(); ++c) {
			const float *in = src.getReadPointer(std::min(c, have - 1));
			float *o = view.getWritePointer(c);
			for (int s = 0; s < len; ++s) {
				const int64_t at = pos + s;
				const double g = std::min({1.0, from > 0 ? double(at - from + 1) / fade : 1.0, double(to - at) / fade});
				o[s] = in[at] * float(g);
			}
		}
	}

	// The band (Butterworth, 8th order each side: a high-pass at its bottom, a low-pass at its top)
	// over what is heard, worked out again on the audio thread when it changes.
	struct Biquad {
		double b0, b1, b2, a1, a2;
	};
	void designBand(float low, float high)
	{
		constexpr double q[] = {0.50979558, 0.60134489, 0.89997622, 2.56291545};
		const bool wasOff = m_stages == 0;
		m_stages = 0;
		const auto add = [&](double f, double qq, bool highPass) {
			const double w = juce::MathConstants<double>::twoPi * f / m_scene.rate, cs = std::cos(w), alpha = std::sin(w) / (2 * qq);
			const double a0 = 1 + alpha;
			const double b0 = highPass ? (1 + cs) / 2 : (1 - cs) / 2, b1 = highPass ? -(1 + cs) : 1 - cs;
			m_biquads[size_t(m_stages++)] = {b0 / a0, b1 / a0, b0 / a0, -2 * cs / a0, (1 - alpha) / a0};
		};
		if (high > low) {
			if (low > 20)
				for (double qq : q)
					add(low, qq, true);
			if (high < 0.45 * m_scene.rate)
				for (double qq : q)
					add(high, qq, false);
		}
		if (wasOff)
			for (auto &ch : m_z)
				for (auto &st : ch)
					st[0] = st[1] = 0;
		m_bandLowSet = low;
		m_bandHighSet = high;
	}
	void applyBand(float *const *out, int numOut, int n)
	{
		const float low = m_bandLow.load(), high = m_bandHigh.load();
		if (low != m_bandLowSet || high != m_bandHighSet)
			designBand(low, high);
		for (int c = 0; c < std::min(numOut, kBandChannels); ++c)
			for (int k = 0; k < m_stages; ++k) {
				const auto &b = m_biquads[size_t(k)];
				auto &z = m_z[size_t(c)][size_t(k)];
				for (int s = 0; s < n; ++s) {
					const double x = out[c][s], y = b.b0 * x + z[0];
					z[0] = b.b1 * x - b.a1 * y + z[1];
					z[1] = b.b2 * x - b.a2 * y;
					out[c][s] = float(y);
				}
			}
	}

	void timerCallback() override
	{
		if (!m_loading && m_next != juce::File())
			load(juce::File(m_next), m_nextAgain);
		if (!isShowing())
			return;
		m_spectrum.update();
		if (m_playing)
			repaint(getLocalBounds().withBottom(m_spectrum.getY())); // the position and the meters
	}

	// ------------------------------------------------------------------ audio
	void audioDeviceAboutToStart(juce::AudioIODevice *) override {}
	void audioDeviceStopped() override {}

	void audioDeviceIOCallbackWithContext(const float *const *, int, float *const *out, int numOut, int n,
	                                      const juce::AudioIODeviceCallbackContext &) override
	{
		for (int c = 0; c < numOut; ++c)
			juce::FloatVectorOperations::clear(out[c], n);
		if (!m_playing || m_players.empty())
			return;
		// Every source plays from its loop; one whose plugin is loaded (Edit), from the plugin while all
		// of the loop plays, and from its loop too in a part of it.
		if (m_full.size() != m_players.size() || m_mix.size() != m_players.size())
			return;
		const int64_t from = m_partFrom.load(), to = m_partTo.load();
		const bool part = (from > 0 || to < m_loop) && to > from;
		const int64_t start = part ? from : 0, end = part ? to : m_loop;
		if (m_restart.exchange(false)) {
			if (!part)
				for (auto &p : m_players)
					if (p != nullptr)
						p->reset();
			m_position = start;
			m_shift = 0;
		}
		if (const int64_t at = m_seek.exchange(-1); at >= 0 && part)
			m_position = at;
		if (const int64_t by = m_shift.exchange(0); by != 0 && part)
			m_position = m_position.load() + by;
		const int left = m_selected, right = m_dual ? m_right.load() : left;
		const bool dual = m_dual;
		for (int done = 0; done < n;) {
			// Up to the loop's (or the part's) end; there every source starts over.
			int64_t pos = m_position.load();
			if (pos < start || pos >= end) // the part has moved
				pos = start;
			const int len = int(std::min<int64_t>({int64_t(n - done), end - pos, int64_t(m_mix[0].getNumSamples())}));
			for (size_t i = 0; i < m_players.size(); ++i) {
				auto &buf = m_mix[i];
				juce::AudioBuffer<float> view(buf.getArrayOfWritePointers(), buf.getNumChannels(), 0, len);
				if (part || m_players[i] == nullptr)
					playRender(i, view, pos, len, start, end);
				else
					m_players[i]->process(view, pos);
				const int heardCh = std::min(m_full[i].getNumChannels(), view.getNumChannels()); // heard(): the main pair
				m_meters[i] = std::max(view.getRMSLevel(0, 0, len), m_meters[i].load() * 0.95f);
				m_spectrum.tap(i).push(view, heardCh, len, m_autoGain[i]);
				// Ramp each source's gain in each ear toward on (the selected one; in dual mode, the
				// left ear's and the right ear's) or off: 5 ms. Dual: each source in mono, the left ear
				// on the first output, the right on the others.
				const float step = float(1.0 / (0.005 * m_scene.rate));
				const float targetL = int(i) == left ? 1.0f : 0.0f, targetR = int(i) == right ? 1.0f : 0.0f;
				const int last = view.getNumChannels() - 1;
				for (int s = 0; s < len; ++s) {
					m_gainsL[i] += juce::jlimit(-step, step, targetL - m_gainsL[i]);
					m_gainsR[i] += juce::jlimit(-step, step, targetR - m_gainsR[i]);
					const float gl = m_gainsL[i] * m_autoGain[i], gr = m_gainsR[i] * m_autoGain[i];
					if (gl <= 0 && gr <= 0)
						continue;
					const float mono = heardCh > 1 ? 0.5f * (view.getSample(0, s) + view.getSample(1, s)) : view.getSample(0, s);
					for (int c = 0; c < numOut; ++c)
						out[c][done + s] += (c == 0 ? gl : gr) * (dual ? mono : view.getSample(std::min(c, last), s));
				}
			}
			pos += len;
			done += len;
			if (pos >= end) {
				pos = start;
				if (!part)
					for (auto &p : m_players)
						if (p != nullptr)
							p->reset();
			}
			m_position = pos;
		}
		applyBand(out, numOut, n);
	}

	juce::AudioDeviceManager &m_devices; // the app's, shared by the tests
	juce::AudioPluginFormatManager &m_formats;
	Scene m_scene;
	juce::File m_file;
	bool m_loading = false;   // a scene's loops or a plugin for its editor, being loaded
	juce::File m_next;        // the scene asked for meanwhile
	bool m_nextAgain = false; // every plugin renders for it
	SceneRow m_row;               // its number and name, for the title
	juce::StringArray m_machines; // what the scene tests
	std::vector<std::unique_ptr<Player>> m_players; // one a source: null, but for a plugin loaded for its editor (goLive)
	std::vector<std::unique_ptr<juce::TextButton>> m_sourceButtons, m_editButtons;
	std::vector<std::unique_ptr<EditorWindow>> m_editors;
	std::vector<juce::AudioBuffer<float>> m_mix;
	std::vector<float> m_gainsL, m_gainsR, m_autoGain; // the switch's gains, per ear; the level match's
	std::vector<std::vector<float>> m_renders; // a loop of each source, mono, before its gain
	std::vector<std::atomic<float>> m_meters;
	std::vector<juce::String> m_levelText;
	std::vector<int> m_order;
	std::atomic<int64_t> m_position{0};
	int64_t m_loop = 1;
	std::atomic<int64_t> m_partFrom{0}, m_partTo{1};       // the part looped (all of it: 0, m_loop)
	std::vector<juce::AudioBuffer<float>> m_full;          // each source's loop as heard, before its gain: what plays
	enum class BarDrag { None, New, From, To, Move } m_barDrag = BarDrag::None;
	int64_t m_barAnchor = 0, m_moveFrom = 0;               // where the press was; the part's start then
	std::atomic<int64_t> m_seek{-1}, m_shift{0};           // for the audio thread: play from here (-1: no); the part moved by
	struct Peaks {
		std::vector<float> lo, hi; // per pixel of the waveform, -1 to 1
	};
	std::vector<Peaks> m_peaks; // per source
	std::atomic<float> m_bandLow{0}, m_bandHigh{0};        // the band heard (0, 0: all)
	static constexpr int kBandChannels = 8, kBandStages = 8;
	float m_bandLowSet = 0, m_bandHighSet = 0;             // the audio thread's: what m_biquads are for
	int m_stages = 0;
	std::array<Biquad, kBandStages> m_biquads{};
	std::array<std::array<std::array<double, 2>, kBandStages>, kBandChannels> m_z{};
	std::atomic<int> m_selected{0}, m_right{1}; // heard (dual: left), dual's right
	int m_reference = 0;
	std::atomic<bool> m_playing{false}, m_restart{false}, m_dual{false};
	bool m_isBlind = false, m_revealed = false;
	bool m_waveDb = false; // the waveform's scale: linear, or dB (60 dB, tails show)
	juce::TextButton m_open{"Open"}, m_play{"Play"}, m_match{"Match levels"}, m_scale{"Waveform: linear"}, m_dualButton{"Dual: off"}, m_blind{"Blind: off"},
		m_reveal{"Reveal"};
	juce::Rectangle<int> m_title;
	juce::Rectangle<float> m_bar; // the waveform
	juce::Rectangle<int> m_waveCaption; // over it: the part looped, the key
	juce::Label m_status;
	Spectrum m_spectrum{{colours::panel, colours::edge, colours::dim, colours::accent, colours::text.withAlpha(0.7f)}};
	std::unique_ptr<juce::FileChooser> m_chooser;

	// Buffers for the audio thread, sized once a scene is loaded (before the callback starts).
	void allocate()
	{
		int most = std::max(4096, m_scene.block * 4);
		if (auto *dev = m_devices.getCurrentAudioDevice())
			most = std::max(most, dev->getCurrentBufferSizeSamples() * 4);
		m_mix.clear();
		for (size_t i = 0; i < m_players.size(); ++i)
			m_mix.emplace_back(2, most); // a source's loop has two channels at most (goLive: its plugin's outputs)
	}
};

// The window's content: the machines down the left, newest first; beside them the shown machine's
// scenes in one list, each set (a folder of scenes: a "test" in the commands and tests.json) under
// its header, the sets newest first, filtered by what is typed above it; and the scene shown, in the
// pane (a Main). A set keeps its scene while another is shown, a machine the set it showed last.
// A set's time is the newest of its files' (a scene or clip changed) and the last time a session
// opened or reloaded it; a machine's, its newest set's. The files are looked at again every 5 s.
class Shell final : public juce::Component, private juce::ListBoxModel, private juce::Timer {
public:
	static constexpr int kNav = 250, kHeader = 44, kRow = 56, kFoot = 64, kTop = 52; // kFoot: the help under the machines

	Shell()
	{
		juce::addDefaultFormatsToManager(m_formats);
		m_devices.initialiseWithDefaultDevices(0, 2);
		m_wanted = juce::JSON::parse(settingsFile()).getProperty("output", {}).toString();
		addAndMakeVisible(m_output);
		m_output.setWantsKeyboardFocus(false);
		m_output.setColour(juce::ComboBox::backgroundColourId, colours::panel);
		m_output.setColour(juce::ComboBox::outlineColourId, colours::edge);
		m_output.setColour(juce::ComboBox::focusedOutlineColourId, colours::accent);
		m_output.setColour(juce::ComboBox::textColourId, colours::text);
		m_output.setColour(juce::ComboBox::arrowColourId, colours::dim);
		m_output.onChange = [this] { pickOutput(); };
		followOutput();
		m_blank = makePane();
		addAndMakeVisible(*m_blank);
		m_pane = makePane();
		m_pane->onLoaded = [this] { loaded(); };
		addChildComponent(*m_pane);
		// The machine's scenes: a list, filtered by what is typed above it (Return: the first match;
		// Esc: all again). The list never takes the keys: Up/Down step through what it shows.
		addChildComponent(m_filter);
		m_filter.setFont(juce::FontOptions(13.0f));
		m_filter.setIndents(8, 7);
		m_filter.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xff1f2227));
		m_filter.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff3a414b));
		m_filter.setColour(juce::TextEditor::focusedOutlineColourId, colours::accent);
		m_filter.setColour(juce::TextEditor::textColourId, colours::text);
		m_filter.setColour(juce::TextEditor::highlightColourId, colours::accent.withAlpha(0.35f));
		m_filter.setColour(juce::CaretComponent::caretColourId, colours::accent);
		m_filter.onTextChange = [this] { rebuildList(); };
		m_filter.onReturnKey = [this] {
			if (currentItem() < 0)
				step(1); // the scene shown is filtered away: the first match
			shown().grabKeyboardFocus();
		};
		m_filter.onEscapeKey = [this] {
			m_filter.clear();
			rebuildList();
			follow();
			shown().grabKeyboardFocus();
		};
		addChildComponent(m_list);
		m_list.setModel(this);
		m_list.setRowHeight(30);
		m_list.setWantsKeyboardFocus(false);
		m_list.setColour(juce::ListBox::backgroundColourId, colours::background);
		m_list.getVerticalScrollBar().setColour(juce::ScrollBar::thumbColourId, colours::edge);
		setWantsKeyboardFocus(true);
		setSize(kNav + 1190, 820);
		startTimerHz(5);
	}
	~Shell() override
	{
		m_list.setModel(nullptr);
		m_pane.reset();
		m_blank.reset();
	}

	std::function<void()> changed; // the sets, or the scene shown, changed (the app saves them)

	// Into the set on the scene's folder, else a new one; shows it, the scene loaded.
	void open(const juce::File &file)
	{
		int i = find(file);
		if (i < 0) {
			m_tests.push_back(std::make_unique<Test>());
			m_tests.back()->folder = file.getParentDirectory();
			describe(*m_tests.back(), file);
			i = int(m_tests.size()) - 1;
		}
		auto &t = *m_tests[size_t(i)];
		t.touched = juce::Time::getCurrentTime();
		scan(t);
		count(t);
		regroup();
		show(i, file, Load::Again);
	}

	// The set on `path` (a scene or its folder; none: the one shown) is listed again, and the scene
	// shown, if it is that set's, loads again: a source whose scene or plugin has changed since its
	// loop was stored renders again.
	void reload(const juce::File &path)
	{
		const int i = path == juce::File() ? m_shown : find(path);
		if (i < 0 || i >= int(m_tests.size()))
			return;
		auto &t = *m_tests[size_t(i)];
		t.touched = juce::Time::getCurrentTime();
		scan(t);
		count(t);
		regroup();
		if (i == m_shown)
			m_pane->reload();
		if (changed)
			changed();
	}

	void remove(const juce::File &path)
	{
		const int i = path == juce::File() ? m_shown : find(path);
		if (i >= 0 && i < int(m_tests.size()))
			removeIf([i](int k) { return k == i; }, -1);
	}

	// {"tests": [{"scene": path, "touched": ms}, ...], "shown": n}
	juce::var saved() const
	{
		juce::Array<juce::var> list;
		for (const auto &t : m_tests) {
			auto *o = new juce::DynamicObject();
			o->setProperty("scene", t->scene.getFullPathName());
			o->setProperty("touched", t->touched.toMilliseconds());
			list.add(juce::var(o));
		}
		auto *o = new juce::DynamicObject();
		o->setProperty("tests", list);
		o->setProperty("shown", m_shown);
		return juce::var(o);
	}
	void restore(const juce::var &saved)
	{
		if (const auto *list = saved.getProperty("tests", {}).getArray())
			for (const auto &e : *list) {
				const juce::File file(e.getProperty("scene", {}).toString());
				if (!juce::File::isAbsolutePath(file.getFullPathName()) || !file.existsAsFile() || find(file) >= 0)
					continue;
				m_tests.push_back(std::make_unique<Test>());
				auto &t = *m_tests.back();
				t.folder = file.getParentDirectory();
				t.scene = file;
				t.touched = juce::Time(juce::int64(e.getProperty("touched", 0)));
				describe(t, file);
				scan(t);
			}
		regroup();
		if (!m_tests.empty())
			show(std::clamp(int(saved.getProperty("shown", 0)), 0, int(m_tests.size()) - 1));
	}

	Main &shown() { return m_shown >= 0 ? *m_pane : *m_blank; }

	// [ ]: the machine above or below; Up/Down: the scene above or below in the list, Shift: the set
	// (the pane passes them on).
	bool keyPressed(const juce::KeyPress &k) override
	{
		const auto c = k.getTextCharacter();
		if ((c == '[' || c == ']') && !m_groups.empty()) {
			const int n = int(m_groups.size()), g = std::max(0, groupOf(m_shown));
			showGroup((g + (c == '[' ? -1 : 1) + n) % n);
			return true;
		}
		if (k.getKeyCode() == juce::KeyPress::upKey || k.getKeyCode() == juce::KeyPress::downKey) {
			const int by = k.getKeyCode() == juce::KeyPress::upKey ? -1 : 1;
			k.getModifiers().isShiftDown() ? stepSet(by) : step(by);
			return true;
		}
		return false;
	}

	void paint(juce::Graphics &g) override
	{
		g.fillAll(colours::background);
		paintNav(g);
		paintTop(g);
	}

	void resized() override
	{
		auto pane = getLocalBounds().withTrimmedLeft(kNav).withTrimmedTop(kTop);
		m_output.setBounds(getWidth() - 20 - 300, (kTop - 32) / 2, 300, 32);
		m_blank->setBounds(pane);
		auto side = pane.removeFromLeft(pane.getWidth() >= 1000 ? 340 : 260);
		m_filter.setBounds(side.removeFromTop(48).reduced(12, 8));
		m_list.setBounds(side.withTrimmedRight(1));
		m_pane->setBounds(pane);
		clampScroll();
	}

	void mouseDown(const juce::MouseEvent &e) override
	{
		const int gi = rowAt(e.getPosition());
		if (gi < 0)
			return;
		const auto name = m_groups[size_t(gi)].name;
		if (!e.mods.isPopupMenu()) {
			if (closeBounds(gi).contains(e.getPosition()))
				removeMachines([name](const Group &g) { return g.name == name; }, {});
			else
				showGroup(gi);
			return;
		}
		juce::PopupMenu menu;
		menu.addItem(1, "Reload");
		menu.addItem(2, "Remove");
		menu.addItem(3, "Remove the ones below", gi + 1 < int(m_groups.size()));
		menu.addItem(4, "Remove all others", m_groups.size() > 1);
		menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(localAreaToGlobal(rowBounds(gi))),
		                   [this, name](int r) {
			                   const int at = groupNamed(name); // the list may have changed meanwhile
			                   if (at < 0)
				                   return;
			                   if (r == 1)
				                   reload(m_tests[size_t(remembered(at))]->folder);
			                   else if (r == 2)
				                   removeMachines([name](const Group &g) { return g.name == name; }, {});
			                   else if (r == 3) {
				                   const auto below = groupTime(at);
				                   removeMachines([below, name](const Group &g) { return g.name != name && g.updated <= below; }, name);
			                   } else if (r == 4)
				                   removeMachines([name](const Group &g) { return g.name != name; }, name);
		                   });
	}

	void mouseMove(const juce::MouseEvent &e) override
	{
		const int gi = rowAt(e.getPosition());
		const bool close = gi >= 0 && closeBounds(gi).contains(e.getPosition());
		if (gi != m_hover || close != m_hoverClose) {
			m_hover = gi;
			m_hoverClose = close;
			repaint(getLocalBounds().removeFromLeft(kNav));
		}
	}
	void mouseExit(const juce::MouseEvent &) override
	{
		m_hover = -1;
		m_hoverClose = false;
		repaint(getLocalBounds().removeFromLeft(kNav));
	}

	// Over the machines (a pane passes on the wheel it doesn't use, so check where)
	void mouseWheelMove(const juce::MouseEvent &e, const juce::MouseWheelDetails &wheel) override
	{
		if (e.x >= kNav)
			return;
		m_scroll -= juce::roundToInt(wheel.deltaY * 224.0f); // as juce::Viewport's step
		clampScroll();
		mouseMove(e);
		repaint(getLocalBounds().removeFromLeft(kNav));
	}

private:
	struct Test {
		juce::File folder, scene; // scene: the one it shows (in the pane, while it is the set shown)
		juce::StringArray machines;
		juce::String where; // the folder's last three parts
		int scenes = 0;
		std::vector<SceneRow> rows; // its scenes, read when its machine is shown (listed), until they change
		bool listed = false;
		juce::Time touched, changedOn, shownAt; // a session opened it; its newest file; last shown here
		juce::Time updated() const { return std::max(touched, changedOn); }
	};
	// A machine: its sets (positions in m_tests, newest first), its time and how many scenes.
	struct Group {
		juce::String name;
		std::vector<int> sets;
		juce::Time updated;
		int scenes = 0;
	};
	// A row of the scene list: a set's header (scene -1), or one of its scenes (a place in its rows).
	struct Item {
		int test = 0, scene = -1;
	};
	// How show() loads the set's scene: unless it is the one in the pane; again (a source whose
	// scene or plugin has changed renders again); again, every plugin source rendered again.
	enum class Load { IfNew, Again, Rendered };

	static juce::String nameOf(const Test &t)
	{
		return t.machines.isEmpty() ? t.where.upToFirstOccurrenceOf("/", false, false) : t.machines.joinIntoString(", ");
	}
	static juce::String when(juce::Time t)
	{
		return t.toMilliseconds() <= 0 ? juce::String() : juce::String(t.getDayOfMonth()) + " " + t.getMonthName(true) + " " + t.formatted("%H:%M");
	}
	// The set's name on its header: its folder's, or with the folder above when another set of the
	// machine has the same.
	juce::String label(int i) const
	{
		const auto &t = *m_tests[size_t(i)];
		const auto name = t.folder.getFileName();
		for (size_t k = 0; k < m_tests.size(); ++k)
			if (int(k) != i && m_tests[k]->folder.getFileName() == name && nameOf(*m_tests[k]) == nameOf(t))
				return t.folder.getParentDirectory().getFileName() + "/" + name;
		return name;
	}

	// The newest of the set's files (not the hidden ones: Finder's .DS_Store).
	static void scan(Test &t)
	{
		juce::Time newest;
		int seen = 0;
		for (const auto &entry : juce::RangedDirectoryIterator(t.folder, true, "*", juce::File::findFiles)) {
			if (++seen > 5000)
				break;
			if (!entry.getFile().getFileName().startsWithChar('.'))
				newest = std::max(newest, entry.getModificationTime());
		}
		t.changedOn = newest;
	}
	// How many scenes the set has now, new ones given their numbers (a set's run on); its rows are
	// read again the next time its machine's list is made.
	static void count(Test &t)
	{
		const auto scenes = scenesIn(t.folder);
		SceneIds::get().give(scenes);
		t.scenes = scenes.size();
		t.listed = false;
	}

	void regroup()
	{
		std::map<juce::String, Group> by;
		for (size_t i = 0; i < m_tests.size(); ++i) {
			const auto &t = *m_tests[i];
			auto &g = by[nameOf(t)];
			g.name = nameOf(t);
			g.sets.push_back(int(i));
			g.updated = std::max(g.updated, t.updated());
			g.scenes += t.scenes;
		}
		m_groups.clear();
		for (auto &entry : by) {
			auto &g = entry.second;
			std::stable_sort(g.sets.begin(), g.sets.end(), [this](int a, int b) { return m_tests[size_t(b)]->updated() < m_tests[size_t(a)]->updated(); });
			m_groups.push_back(std::move(g));
		}
		std::stable_sort(m_groups.begin(), m_groups.end(), [](const Group &a, const Group &b) { return b.updated < a.updated; });
		clampScroll();
		rebuildList();
		repaint();
	}
	int groupOf(int test) const
	{
		for (size_t g = 0; g < m_groups.size(); ++g)
			if (std::find(m_groups[g].sets.begin(), m_groups[g].sets.end(), test) != m_groups[g].sets.end())
				return int(g);
		return -1;
	}
	int groupNamed(const juce::String &name) const
	{
		for (size_t g = 0; g < m_groups.size(); ++g)
			if (m_groups[g].name == name)
				return int(g);
		return -1;
	}
	juce::Time groupTime(int g) const { return m_groups[size_t(g)].updated; }
	// The machine's set to show: the one shown here last, else its newest.
	int remembered(int g) const
	{
		const auto &sets = m_groups[size_t(g)].sets;
		int best = sets.front();
		for (int i : sets)
			if (m_tests[size_t(best)]->shownAt < m_tests[size_t(i)]->shownAt)
				best = i;
		return best;
	}
	void showGroup(int g)
	{
		if (g >= 0 && g < int(m_groups.size()))
			show(remembered(g));
	}

	// Takes off the sets of the machines `drop` picks; shows the set shown before if it stays, else
	// machine `keep`'s.
	void removeMachines(const std::function<bool(const Group &)> &drop, const juce::String &keep)
	{
		std::set<juce::String> names;
		for (const auto &g : m_groups)
			if (drop(g))
				names.insert(g.name);
		const int k = groupNamed(keep);
		removeIf([this, names](int i) { return names.count(nameOf(*m_tests[size_t(i)])) > 0; }, k >= 0 ? remembered(k) : -1);
	}
	// Takes off the sets `drop` picks (by position); shows the one shown before if it stays, else
	// set `fallback` (a position before the removal, kept), else the newest machine's.
	void removeIf(const std::function<bool(int)> &drop, int fallback)
	{
		const Test *was = m_shown >= 0 ? m_tests[size_t(m_shown)].get() : nullptr;
		const Test *alt = fallback >= 0 && fallback < int(m_tests.size()) ? m_tests[size_t(fallback)].get() : nullptr;
		std::vector<std::unique_ptr<Test>> kept;
		for (size_t i = 0; i < m_tests.size(); ++i)
			if (!drop(int(i)))
				kept.push_back(std::move(m_tests[i]));
		m_tests = std::move(kept);
		m_shown = -1;
		m_hover = -1;
		regroup();
		int next = -1;
		for (size_t i = 0; i < m_tests.size(); ++i)
			if (m_tests[i].get() == was || (m_tests[i].get() == alt && next < 0))
				next = int(i);
		if (next < 0 && !m_groups.empty())
			next = remembered(0);
		if (next >= 0)
			show(next);
		else
			showBlank();
		if (changed)
			changed();
	}

	// ------------------------------------------------------------------ the machines
	juce::Rectangle<int> listArea() const { return {0, kHeader, kNav - 1, std::max(0, getHeight() - kHeader - kFoot)}; }
	juce::Rectangle<int> rowBounds(int g) const { return {0, kHeader + g * kRow - m_scroll, kNav - 1, kRow}; }
	juce::Rectangle<int> closeBounds(int g) const { return rowBounds(g).reduced(16, 8).removeFromRight(18).withSizeKeepingCentre(18, 18); }
	int rowAt(juce::Point<int> p) const
	{
		if (!listArea().contains(p))
			return -1;
		const int g = (p.y - kHeader + m_scroll) / kRow;
		return g < int(m_groups.size()) ? g : -1;
	}
	void clampScroll() { m_scroll = std::clamp(m_scroll, 0, std::max(0, int(m_groups.size()) * kRow - listArea().getHeight())); }
	void scrollTo(int g)
	{
		if (g < 0)
			return;
		const auto list = listArea();
		const auto row = rowBounds(g);
		if (row.getY() < list.getY())
			m_scroll -= list.getY() - row.getY();
		else if (row.getBottom() > list.getBottom())
			m_scroll += row.getBottom() - list.getBottom();
		clampScroll();
	}

	void paintNav(juce::Graphics &g)
	{
		const auto nav = getLocalBounds().removeFromLeft(kNav).toFloat();
		g.setColour(colours::panel);
		g.fillRect(nav);
		g.setColour(colours::edge);
		g.fillRect(nav.withX(nav.getRight() - 1).withWidth(1));
		g.setColour(colours::dim);
		g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
		g.drawText("MACHINES", juce::Rectangle<float>(16, 0, kNav - 32, kHeader), juce::Justification::centredLeft);
		const int shown = groupOf(m_shown);
		g.saveState();
		g.reduceClipRegion(listArea());
		for (size_t gi = 0; gi < m_groups.size(); ++gi) {
			const auto &grp = m_groups[gi];
			const auto row = rowBounds(int(gi)).toFloat();
			if (!row.intersects(listArea().toFloat()))
				continue;
			const bool on = int(gi) == shown, hover = int(gi) == m_hover, playing = on && m_pane->isPlaying();
			if (on) {
				g.setColour(colours::accentDim);
				g.fillRect(row);
				g.setColour(colours::accent);
				g.fillRect(row.withWidth(3));
			}
			const auto text = row.reduced(16, 8);
			g.setColour(on ? colours::accent : colours::text);
			g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
			g.drawText(grp.name, text.withHeight(20).withTrimmedRight(hover ? 22 : 14), juce::Justification::centredLeft, true);
			juce::String line = when(grp.updated);
			if (grp.sets.size() > 1)
				line << (line.isEmpty() ? "" : dot()) << int(grp.sets.size()) << " sets";
			line << (line.isEmpty() ? "" : dot()) << grp.scenes << (grp.scenes == 1 ? " scene" : " scenes");
			g.setColour(colours::dim);
			g.setFont(juce::FontOptions(12.0f));
			g.drawText(line, text.withTrimmedTop(22).withHeight(18).withTrimmedRight(hover ? 22 : 0), juce::Justification::centredLeft, true);
			if (hover) {
				const auto x = closeBounds(int(gi)).toFloat();
				g.setColour(m_hoverClose ? colours::text : colours::dim);
				g.drawLine(x.getX() + 4, x.getY() + 4, x.getRight() - 4, x.getBottom() - 4, 1.5f);
				g.drawLine(x.getRight() - 4, x.getY() + 4, x.getX() + 4, x.getBottom() - 4, 1.5f);
			} else if (playing) {
				g.setColour(colours::accent);
				g.fillEllipse(text.getRight() - 8, text.getY() + 6, 8, 8);
			}
		}
		g.restoreState();
		const auto list = listArea();
		const int content = int(m_groups.size()) * kRow;
		if (content > list.getHeight()) { // where the list is scrolled to
			const float h = std::max(24.0f, float(list.getHeight()) * float(list.getHeight()) / float(content));
			const float y = float(list.getY()) + float(m_scroll) / float(content - list.getHeight()) * (float(list.getHeight()) - h);
			g.setColour(colours::edge);
			g.fillRoundedRectangle(float(kNav - 6), y, 3.0f, h, 1.5f);
		}
		g.setColour(colours::dim);
		g.setFont(juce::FontOptions(12.0f));
		g.drawFittedText(m_tests.empty() ? juce::String("Open a scene, or drop one here")
		                                 : juce::String(juce::CharPointer_UTF8("Newest first. [ ]: machine. \xc3\x97 removes one; right-click for more.")),
		                 juce::Rectangle<int>(16, getHeight() - 56, kNav - 32, 44), juce::Justification::bottomLeft, 3);
	}

	// Over the list and the pane: the machine shown, the output.
	void paintTop(juce::Graphics &g)
	{
		g.setColour(colours::edge);
		g.fillRect(kNav, kTop - 1, getWidth() - kNav, 1);
		const int gi = groupOf(m_shown);
		if (gi < 0)
			return;
		g.fillRect(m_list.getRight(), kTop, 1, getHeight() - kTop); // between the list and the pane
		g.setColour(colours::dim);
		g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
		g.drawText("OUTPUT", m_output.getBounds().translated(-70, 0).withWidth(62), juce::Justification::centredRight);
		g.setColour(colours::accent);
		g.setFont(juce::FontOptions(19.0f, juce::Font::bold));
		g.drawText(m_groups[size_t(gi)].name, juce::Rectangle<int>(kNav + 20, 0, m_output.getX() - 90 - (kNav + 20), kTop - 1),
		           juce::Justification::centredLeft, true);
	}

	// ------------------------------------------------------------------ the scenes, one list a machine
	static juce::String dot() { return juce::String(juce::CharPointer_UTF8(" \xc2\xb7 ")); }

	// The shown machine's scenes: each set under its header, the sets newest first, each set's
	// scenes in their own order (by number). The filter leaves the scenes with every word typed in
	// their number, name, file, recording or set; a set it leaves none of loses its header too.
	void rebuildList()
	{
		m_items.clear();
		juce::StringArray words;
		words.addTokens(m_filter.getText().toLowerCase(), " ", "");
		words.removeEmptyStrings();
		int total = 0;
		if (const int gi = groupOf(m_shown); gi >= 0)
			for (int i : m_groups[size_t(gi)].sets) {
				auto &t = *m_tests[size_t(i)];
				if (!t.listed) {
					t.rows.clear();
					for (const auto &f : scenesIn(t.folder))
						t.rows.push_back(describeScene(f));
					t.listed = true;
				}
				total += int(t.rows.size());
				const auto set = label(i).toLowerCase();
				const size_t header = m_items.size();
				m_items.push_back({i, -1});
				for (size_t k = 0; k < t.rows.size(); ++k) {
					const auto &r = t.rows[k];
					const auto hay = (juce::String(r.id) + " " + r.name + " " + r.file + " " + r.recording).toLowerCase() + " " + set;
					bool all = true;
					for (const auto &w : words)
						all = all && hay.contains(w);
					if (all)
						m_items.push_back({i, int(k)});
				}
				if (!words.isEmpty() && m_items.size() == header + 1)
					m_items.pop_back();
			}
		m_filter.setTextToShowWhenEmpty("Filter the " + juce::String(total) + (total == 1 ? " scene" : " scenes"), colours::dim);
		m_filter.repaint();
		m_list.updateContent();
		m_list.repaint();
	}
	const SceneRow *rowOf(const Item &it) const
	{
		if (it.test < 0 || it.test >= int(m_tests.size()) || it.scene < 0 || it.scene >= int(m_tests[size_t(it.test)]->rows.size()))
			return nullptr;
		return &m_tests[size_t(it.test)]->rows[size_t(it.scene)];
	}
	// Where the scene shown is in the list (-1: filtered away).
	int currentItem() const
	{
		if (m_shown < 0)
			return -1;
		for (size_t k = 0; k < m_items.size(); ++k)
			if (const auto *r = rowOf(m_items[k]); r != nullptr && m_items[k].test == m_shown && r->path == m_tests[size_t(m_shown)]->scene)
				return int(k);
		return -1;
	}
	// The list scrolled to the scene shown.
	void follow()
	{
		if (const int at = currentItem(); at >= 0)
			m_list.scrollToEnsureRowIsOnscreen(at);
	}
	void openItem(Item it)
	{
		if (const auto *r = rowOf(it))
			show(it.test, r->path);
	}
	// Up/Down: the scene above or below in the list, into the next set at a set's end (the scene
	// shown filtered away: the first the list has).
	void step(int by)
	{
		const int at = currentItem();
		for (int k = at < 0 ? 0 : at + by; k >= 0 && k < int(m_items.size()); k += at < 0 ? 1 : by)
			if (m_items[size_t(k)].scene >= 0) {
				openItem(m_items[size_t(k)]);
				return;
			}
	}
	// Shift+Up/Down: the set above or below, at the scene it showed last (its first in the list, if
	// that one is filtered away).
	void stepSet(int by)
	{
		std::vector<int> sets; // the sets with scenes in the list, in its order
		for (const auto &it : m_items)
			if (it.scene >= 0 && (sets.empty() || sets.back() != it.test))
				sets.push_back(it.test);
		const auto at = std::find(sets.begin(), sets.end(), m_shown);
		const int k = at == sets.end() ? 0 : int(at - sets.begin()) + by;
		if (k < 0 || k >= int(sets.size()))
			return;
		const int test = sets[size_t(k)];
		juce::File first, own;
		for (const auto &it : m_items)
			if (const auto *r = rowOf(it); r != nullptr && it.test == test) {
				if (first == juce::File())
					first = r->path;
				if (r->path == m_tests[size_t(test)]->scene)
					own = r->path;
			}
		if (first != juce::File())
			show(test, own != juce::File() ? own : first);
	}

	int getNumRows() override { return int(m_items.size()); }
	void paintListBoxItem(int k, juce::Graphics &g, int w, int h, bool) override
	{
		if (k < 0 || k >= int(m_items.size()) || m_items[size_t(k)].test >= int(m_tests.size()))
			return;
		const auto it = m_items[size_t(k)];
		const auto &t = *m_tests[size_t(it.test)];
		auto box = juce::Rectangle<int>(0, 0, w, h).reduced(12, 0);
		if (it.scene < 0) { // a set: its name, how many scenes, when it last changed
			g.fillAll(colours::panel);
			g.setColour(colours::edge);
			g.fillRect(0, 0, w, 1);
			const auto right = juce::String(t.scenes) + dot() + when(t.updated());
			const juce::Font small(juce::FontOptions(11.0f));
			g.setFont(small);
			g.setColour(colours::dim);
			g.drawText(right, box.removeFromRight(juce::GlyphArrangement::getStringWidthInt(small, right) + 2), juce::Justification::centredRight);
			box.removeFromRight(8);
			g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
			g.setColour(it.test == m_shown ? colours::accent : colours::text);
			g.drawText(label(it.test), box, juce::Justification::centredLeft, true);
			return;
		}
		const auto *r = rowOf(it);
		if (r == nullptr)
			return;
		const bool on = it.test == m_shown && r->path == t.scene;
		if (on) {
			g.fillAll(colours::accentDim);
			g.setColour(colours::accent);
			g.fillRect(0, 0, 3, h);
		}
		g.setFont(juce::FontOptions(13.0f));
		g.setColour(on ? colours::accent : colours::dim);
		g.drawText(juce::String(r->id), box.removeFromLeft(34), juce::Justification::centredRight);
		box.removeFromLeft(10);
		g.setFont(juce::FontOptions(12.0f));
		g.setColour(colours::dim);
		g.drawText(juce::String(r->seconds, 1) + " s", box.removeFromRight(44), juce::Justification::centredRight);
		box.removeFromRight(8);
		g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
		g.setColour(on ? colours::accent : colours::text);
		g.drawText(r->name, box, juce::Justification::centredLeft, true);
	}
	// A click: the scene, or the set at the scene it showed last. A right-click: a scene's plugins
	// rendered again (whatever its stored loops say), a set reloaded or taken off.
	void listBoxItemClicked(int k, const juce::MouseEvent &e) override
	{
		if (k < 0 || k >= int(m_items.size()))
			return;
		const auto it = m_items[size_t(k)];
		const auto folder = m_tests[size_t(it.test)]->folder;
		const auto *r = rowOf(it);
		const auto scene = r != nullptr ? r->path : juce::File();
		if (!e.mods.isPopupMenu()) {
			show(it.test, scene);
			return;
		}
		juce::PopupMenu menu;
		if (it.scene < 0) {
			menu.addItem(1, "Reload");
			menu.addItem(2, "Remove");
		} else
			menu.addItem(3, "Render again");
		menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(m_list).withMousePosition(), [this, folder, scene](int picked) {
			const int i = find(folder); // the sets may have changed meanwhile
			if (i < 0)
				return;
			if (picked == 1)
				reload(folder);
			else if (picked == 2)
				remove(folder);
			else if (picked == 3 && scene.existsAsFile())
				show(i, scene, Load::Rendered);
		});
	}

	// ------------------------------------------------------------------ sets
	// The set on a scene's folder, or on a folder.
	int find(const juce::File &path) const
	{
		const auto folder = path.isDirectory() ? path : path.getParentDirectory();
		for (size_t i = 0; i < m_tests.size(); ++i)
			if (m_tests[i]->folder == folder)
				return int(i);
		return -1;
	}

	// The set's machine: the machines its scene tests, else the first that another scene in its
	// folder names (a scene of recordings only names none).
	void describe(Test &t, const juce::File &scene)
	{
		juce::String error;
		const auto templates = Templates::load(Templates::standardFiles(), error);
		t.machines = machinesOf(scene, templates);
		for (const auto &other : t.folder.findChildFiles(juce::File::findFiles, false, "*.json"))
			if (t.machines.isEmpty())
				t.machines = machinesOf(other, templates);
		count(t);
		juce::StringArray parts;
		for (auto f = t.folder; parts.size() < 3 && f.getParentDirectory() != f; f = f.getParentDirectory())
			parts.insert(0, f.getFileName());
		t.where = parts.joinIntoString("/");
	}

	std::unique_ptr<Main> makePane()
	{
		auto pane = std::make_unique<Main>(m_devices, m_formats);
		pane->onOpen = [this](const juce::File &f) { open(f); };
		return pane;
	}

	// Shows set i with its scene in the pane (`file`, if given, is its scene from now on), playing on
	// if the pane was. The filter starts again when the machine changes.
	void show(int i, juce::File file = {}, Load how = Load::IfNew)
	{
		auto &t = *m_tests[size_t(i)];
		if (m_shown < 0 || m_shown >= int(m_tests.size()) || nameOf(*m_tests[size_t(m_shown)]) != nameOf(t))
			m_filter.clear();
		if (file != juce::File())
			t.scene = file;
		if (!t.scene.existsAsFile()) // its scene is gone: its first
			if (const auto scenes = scenesIn(t.folder); !scenes.isEmpty())
				t.scene = scenes[0];
		m_shown = i;
		t.shownAt = juce::Time::getCurrentTime();
		m_blank->setVisible(false);
		for (auto *c : std::initializer_list<juce::Component *>{m_pane.get(), &m_filter, &m_list})
			c->setVisible(true);
		if (how != Load::IfNew || m_pane->file() != t.scene)
			m_pane->load(t.scene, how == Load::Rendered); // loaded() follows
		rebuildList();
		follow();
		scrollTo(groupOf(i));
		m_pane->grabKeyboardFocus();
		repaint();
		if (changed)
			changed();
	}
	// The pane loaded a scene: the set's machines are that scene's (a scene of recordings only names
	// none: the name it had).
	void loaded()
	{
		if (m_shown >= 0 && m_shown < int(m_tests.size()) && !m_pane->machines().isEmpty())
			m_tests[size_t(m_shown)]->machines = m_pane->machines();
		regroup();
		follow();
		scrollTo(groupOf(m_shown));
		if (changed)
			changed();
	}

	void showBlank()
	{
		m_shown = -1;
		m_pane->stop();
		for (auto *c : std::initializer_list<juce::Component *>{m_pane.get(), &m_filter, &m_list})
			c->setVisible(false);
		m_blank->setVisible(true);
		m_blank->grabKeyboardFocus();
		rebuildList();
		repaint();
	}

	// The playing dot; every 5 s, the sets' files again (another session's new scene or render).
	void timerCallback() override
	{
		if (++m_ticks % 25 == 0) {
			bool moved = false;
			for (auto &t : m_tests) {
				const auto before = t->changedOn;
				scan(*t);
				if (t->changedOn != before || t->folder.getNumberOfChildFiles(juce::File::findFiles, "*.json") != t->scenes) {
					count(*t); // a scene added, changed or taken away: the list again
					moved = true;
				}
			}
			if (moved)
				regroup();
		}
		if (m_ticks % 5 == 0)
			followOutput();
		repaint(getLocalBounds().removeFromLeft(kNav));
	}

	// ------------------------------------------------------------------ the output
	static juce::File settingsFile() { return appDir().getChildFile("settings.json"); } // {"output": name}
	// The output to play on: the one picked by name while it is connected, else the system's. Opens
	// it when another is open (at another rate, the scene shown loads again), and lists the devices
	// again when they or the system's have changed. Every second.
	void followOutput()
	{
		auto *type = m_devices.getCurrentDeviceTypeObject();
		if (type == nullptr)
			return;
		const auto names = type->getDeviceNames(false);
		const auto system = names.isEmpty() ? juce::String() : names[std::max(0, type->getDefaultDeviceIndex(false))];
		const auto want = names.contains(m_wanted) ? m_wanted : system;
		auto *dev = m_devices.getCurrentAudioDevice();
		if (want.isNotEmpty() && want != m_tried && (dev == nullptr || dev->getName() != want)) {
			auto setup = m_devices.getAudioDeviceSetup();
			setup.outputDeviceName = want;
			setup.sampleRate = 0; // the device's own
			setup.bufferSize = 0;
			const auto error = m_devices.setAudioDeviceSetup(setup, true);
			m_tried = error.isEmpty() ? juce::String() : want; // don't try a device that failed every second
			if (auto *now = m_devices.getCurrentAudioDevice())
				if (m_pane != nullptr && m_shown >= 0 && m_pane->hasScene() && m_pane->rate() != now->getCurrentSampleRate())
					m_pane->reload();
		}
		if (names != m_outputNames || system != m_systemOutput || m_output.getNumItems() == 0) {
			m_outputNames = names;
			m_systemOutput = system;
			m_output.clear(juce::dontSendNotification);
			m_output.addItem("System output" + (system.isNotEmpty() ? " (" + system.trim() + ")" : juce::String()), 1);
			m_output.addSeparator();
			for (int i = 0; i < names.size(); ++i)
				m_output.addItem(names[i].trim(), i + 2);
			if (m_wanted.isNotEmpty() && !names.contains(m_wanted))
				m_output.addItem(m_wanted.trim() + " (not connected)", kMissing);
		}
		m_output.setSelectedId(m_wanted.isEmpty() ? 1 : names.contains(m_wanted) ? names.indexOf(m_wanted) + 2 : kMissing, juce::dontSendNotification);
	}
	void pickOutput()
	{
		const int id = m_output.getSelectedId();
		if (id == kMissing || id <= 0)
			return;
		m_wanted = id >= 2 ? m_outputNames[id - 2] : juce::String();
		m_tried.clear();
		auto *o = new juce::DynamicObject();
		o->setProperty("output", m_wanted);
		appDir().createDirectory();
		settingsFile().replaceWithText(juce::JSON::toString(juce::var(o)));
		followOutput();
	}

	juce::AudioDeviceManager m_devices;
	juce::ComboBox m_output;           // top right
	static constexpr int kMissing = 1000; // the output picked, not connected now
	juce::String m_wanted;             // picked by name ("": the system's, followed when it changes)
	juce::String m_tried;              // a device that failed to open (not tried again until picked)
	juce::StringArray m_outputNames;   // the devices listed (item id: index + 2)
	juce::String m_systemOutput;       // the system's when last looked
	juce::AudioPluginFormatManager m_formats;
	std::vector<std::unique_ptr<Test>> m_tests;
	std::vector<Group> m_groups;   // the machines, newest first
	std::unique_ptr<Main> m_blank; // shown with no sets: Open and drops
	std::unique_ptr<Main> m_pane;  // the scene shown: the shown set's
	juce::TextEditor m_filter;
	juce::ListBox m_list;
	std::vector<Item> m_items;     // the list's rows: the shown machine's sets and scenes
	int m_shown = -1;
	int m_scroll = 0;              // the machine list's, in pixels
	int m_hover = -1;              // the machine under the mouse (its × shows)
	bool m_hoverClose = false;
	int m_ticks = 0;
};

class Window final : public juce::DocumentWindow {
public:
	Window() : DocumentWindow("Lemus AB", colours::background, DocumentWindow::allButtons)
	{
		setUsingNativeTitleBar(true);
		shell = new Shell();
		setContentOwned(shell, true);
		setResizable(true, false);
		centreWithSize(shell->getWidth(), shell->getHeight());
	}
	void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
	Shell *shell = nullptr;
};

class App final : public juce::JUCEApplication, private juce::Timer {
public:
	const juce::String getApplicationName() override { return "Lemus AB"; }
	const juce::String getApplicationVersion() override { return "0.3"; }
	// One instance for every build (each session builds its own), so all the tests are in one
	// window. A second launch writes its command line into inbox/ and quits; the running one reads
	// it (macOS's open-document events reach anotherInstanceStarted directly). JUCE's own check
	// can't do this: it hands over only between copies at the same path. When the launch that hands
	// over is a newer build, it takes over: the running one saves its tests and starts it. The
	// headless runs (--selftest, --snapshot) are their own.
	bool moreThanOneInstanceAllowed() override { return true; }

	void initialise(const juce::String &commandLine) override
	{
		// [SCENE.json ...] [--reload [PATH]] [--remove PATH] [--selftest OUT.wav [--part FROM TO] [--band LOW HIGH]] [--snapshot OUT.png]:
		// the snapshot writes the window (scene loaded, not playing; after a selftest, its spectrum)
		// and quits, for checks that mustn't make a sound. --which N prints scene N's file and quits.
		// --render PATH [...] renders the loops that are missing or out of date, with no window, and quits.
		const auto args = juce::StringArray::fromTokens(commandLine, true);
		const auto cwd = juce::File::getCurrentWorkingDirectory();
		if (const int w = args.indexOf("--which"); w >= 0) {
			const auto f = w + 1 < args.size() ? SceneIds::get().fileOf(args[w + 1].getIntValue()) : juce::File();
			std::printf("%s\n", f == juce::File() ? "no such scene" : f.getFullPathName().toRawUTF8());
			std::fflush(stdout);
			juce::MessageManager::callAsync([] { juce::JUCEApplicationBase::quit(); });
			return;
		}
		if (args.contains("--render")) {
			juce::Process::setDockIconVisible(false);
			renderAll(args, cwd);
			juce::MessageManager::callAsync([] { juce::JUCEApplicationBase::quit(); });
			return;
		}
		const bool headless = args.contains("--selftest") || args.contains("--snapshot");
		SceneIds::get().setSaving(!headless);
		if (!headless) {
			if (!m_lock.enter(0)) { // running: hand the command line over
				handOver(args, cwd);
				juce::MessageManager::callAsync([] { juce::JUCEApplicationBase::quit(); });
				return;
			}
			appDir().getChildFile("plugins").deleteRecursively(); // no copy is loaded now
			pruneRenders();
			m_built = built(executable());
		}
		m_window = std::make_unique<Window>();
		Shell &shell = *m_window->shell;
		m_window->setVisible(true);
		if (!headless) {
			shell.restore(juce::JSON::parse(testsFile()));
			shell.changed = [this] { save(); };
		}
		run(args, cwd);
		if (!headless) {
			takeInbox();
			startTimer(250);
		}
		Main &main = shell.shown();
		// --part FROM TO (seconds), --band LOW HIGH (Hz): the selftest plays that part, that band
		if (const int p = args.indexOf("--part"); p >= 0 && p + 2 < args.size())
			main.loopPart(args[p + 1].getDoubleValue(), args[p + 2].getDoubleValue());
		if (const int b = args.indexOf("--band"); b >= 0 && b + 2 < args.size())
			main.hearBand(args[b + 1].getFloatValue(), args[b + 2].getFloatValue());
		const int st = args.indexOf("--selftest");
		if (st >= 0 && st + 1 < args.size()) {
			main.selfTest(cwd.getChildFile(args[st + 1].unquoted()));
			if (!args.contains("--snapshot")) {
				juce::MessageManager::callAsync([] { juce::JUCEApplicationBase::quit(); });
				return;
			}
		}
		const int at = args.indexOf("--snapshot");
		if (at >= 0 && at + 1 < args.size()) {
			const auto out = cwd.getChildFile(args[at + 1].unquoted());
			juce::Timer::callAfterDelay(800, [&shell, out] {
				const auto image = shell.createComponentSnapshot(shell.getLocalBounds(), true, 2.0f);
				out.deleteFile();
				juce::FileOutputStream stream(out);
				juce::PNGImageFormat().writeImageToStream(image, stream);
				stream.flush();
				juce::JUCEApplicationBase::quit();
			});
		}
	}

	// A scene opened while the app runs (macOS's open-document event). In a launch that is handing
	// over (no window), `open -a ... SCENE.json`'s scene arrives this way after initialise: it goes
	// over too.
	void anotherInstanceStarted(const juce::String &commandLine) override
	{
		const auto args = juce::StringArray::fromTokens(commandLine, true);
		if (m_window == nullptr)
			handOver(args, juce::File::getCurrentWorkingDirectory());
		else
			run(args, juce::File::getCurrentWorkingDirectory());
	}

	void shutdown() override
	{
		stopTimer();
		m_window.reset();
	}
	void systemRequestedQuit() override { quit(); }

private:
	juce::InterProcessLock m_lock{"Lemus AB, one window"};
	std::unique_ptr<Window> m_window;
	int64_t m_built = 0; // this executable's time when it started

	static juce::File testsFile() { return appDir().getChildFile("tests.json"); }
	static juce::File inbox() { return appDir().getChildFile("inbox"); }
	static juce::File executable() { return juce::File::getSpecialLocation(juce::File::currentExecutableFile); }
	static int64_t built(const juce::File &exe) { return exe.getLastModificationTime().toMilliseconds(); }

	// The rate the app plays at: that of the output picked (settings.json) while it is connected,
	// else of the system's.
	static double outputRate()
	{
		juce::AudioDeviceManager devices;
		devices.initialiseWithDefaultDevices(0, 2);
		const auto wanted = juce::JSON::parse(appDir().getChildFile("settings.json")).getProperty("output", {}).toString();
		if (auto *type = devices.getCurrentDeviceTypeObject(); type != nullptr && type->getDeviceNames(false).contains(wanted)) {
			auto setup = devices.getAudioDeviceSetup();
			if (setup.outputDeviceName != wanted) {
				setup.outputDeviceName = wanted;
				setup.sampleRate = 0; // the device's own
				setup.bufferSize = 0;
				devices.setAudioDeviceSetup(setup, true);
			}
		}
		auto *dev = devices.getCurrentAudioDevice();
		return dev != nullptr ? dev->getCurrentSampleRate() : 48000.0;
	}

	// --render PATH [...] [--again] [--rate HZ]: every plugin source of the scenes (PATH: a scene, or
	// a folder of them) whose stored loop is missing or out of date (--again: all of them) renders
	// now, as the app would the first time it showed the scene, so the app then opens them without
	// loading a plugin. At the rate the app plays at, or HZ. A line a scene that rendered or failed.
	static void renderAll(const juce::StringArray &args, const juce::File &cwd)
	{
		juce::AudioPluginFormatManager formats;
		juce::addDefaultFormatsToManager(formats);
		const int r = args.indexOf("--rate");
		const double rate = r >= 0 && r + 1 < args.size() ? args[r + 1].getDoubleValue() : outputRate();
		const bool again = args.contains("--again");
		juce::Array<juce::File> scenes;
		for (int i = args.indexOf("--render") + 1; i < args.size() && !args[i].startsWith("--"); ++i) {
			const auto path = cwd.getChildFile(args[i].unquoted());
			if (path.isDirectory())
				scenes.addArray(scenesIn(path));
			else
				scenes.add(path);
		}
		juce::String error;
		const auto templates = Templates::load(Templates::standardFiles(), error);
		int rendered = 0, kept = 0, failed = 0;
		for (const auto &file : scenes) {
			auto problem = error;
			auto scene = problem.isEmpty() ? Scene::load(file, templates, problem) : Scene();
			if (problem.isNotEmpty()) {
				std::printf("%s: %s\n", file.getFileName().toRawUTF8(), problem.toRawUTF8());
				++failed;
				continue;
			}
			scene.rate = rate;
			scene.block = std::max(32, scene.block);
			juce::StringArray said;
			for (size_t i = 0; i < scene.sources.size(); ++i) {
				if (scene.sources[i].audio != juce::File())
					continue; // a recording plays from its file
				const auto loop = loopOf(formats, file, scene, i, templates, again);
				++(loop.stored ? kept : loop.made ? rendered : failed);
				if (!loop.stored)
					said.add(scene.sources[i].label + (loop.made ? " rendered" : " FAILED") +
					         (loop.notes.isEmpty() ? juce::String() : " (" + loop.notes.joinIntoString("; ") + ")"));
			}
			if (!said.isEmpty()) {
				std::printf("%s: %s\n", file.getFileName().toRawUTF8(), said.joinIntoString(", ").toRawUTF8());
				std::fflush(stdout);
			}
		}
		std::printf("%d rendered, %d up to date, %d failed, at %.0f Hz\n", rendered, kept, failed, rate);
		std::fflush(stdout);
	}

	static void writeFile(const juce::File &file, const juce::String &text) // whole or not at all
	{
		file.getParentDirectory().createDirectory();
		const auto part = file.getSiblingFile(file.getFileName() + ".part");
		if (part.replaceWithText(text))
			part.moveFileTo(file);
	}

	void save()
	{
		if (m_window != nullptr)
			writeFile(testsFile(), juce::JSON::toString(m_window->shell->saved()));
	}

	// The scenes to open (each into its folder's test), --reload [PATH], --remove PATH.
	void run(const juce::StringArray &args, const juce::File &cwd)
	{
		if (m_window == nullptr)
			return;
		Shell &shell = *m_window->shell;
		bool opened = false;
		for (int i = 0; i < args.size(); ++i) {
			const auto a = args[i].unquoted();
			const bool hasPath = i + 1 < args.size() && !args[i + 1].startsWith("--");
			if (a == "--reload" || a == "--remove") {
				const auto path = hasPath ? cwd.getChildFile(args[++i].unquoted()) : juce::File();
				a == "--reload" ? shell.reload(path) : shell.remove(path);
			} else if (a == "--selftest" || a == "--snapshot" || a == "--rate")
				++i;
			else if (a.endsWith(".json")) {
				shell.open(cwd.getChildFile(a));
				opened = true;
			}
		}
		if (opened && !args.contains("--selftest") && !args.contains("--snapshot")) {
			m_window->toFront(true);
			juce::Process::makeForegroundProcess();
		}
	}

	void handOver(const juce::StringArray &args, const juce::File &cwd)
	{
		auto *o = new juce::DynamicObject();
		o->setProperty("cwd", cwd.getFullPathName());
		o->setProperty("exe", executable().getFullPathName());
		o->setProperty("built", built(executable()));
		juce::Array<juce::var> list;
		for (const auto &a : args)
			list.add(a);
		o->setProperty("args", list);
		writeFile(inbox().getChildFile(juce::String(juce::Time::currentTimeMillis()) + "-" + juce::String::toHexString(juce::Random().nextInt()) + ".json"),
		          juce::JSON::toString(juce::var(o)));
	}

	// The command lines handed over, oldest first. One from a newer build hands the app over to it
	// instead, the command left for the newer one to read.
	void takeInbox()
	{
		auto files = inbox().findChildFiles(juce::File::findFiles, false, "*.json");
		std::sort(files.begin(), files.end(), [](const juce::File &a, const juce::File &b) { return a.getFileName().compareNatural(b.getFileName()) < 0; });
		for (const auto &f : files) {
			const auto json = juce::JSON::parse(f);
			const juce::File exe(json.getProperty("exe", {}).toString());
			// newer than this one was at its start (a build in another folder, or this one's rebuilt)
			if (exe.existsAsFile() && int64_t(json.getProperty("built", 0)) > m_built &&
			    built(exe) == int64_t(json.getProperty("built", 0))) {
				takeOver(exe);
				return;
			}
			f.deleteFile();
			juce::StringArray args;
			if (const auto *list = json.getProperty("args", {}).getArray())
				for (const auto &a : *list)
					args.add(a.toString());
			run(args, juce::File(json.getProperty("cwd", "/").toString()));
		}
	}

	void takeOver(const juce::File &exe)
	{
		stopTimer();
		save();
		m_lock.exit();
		const auto app = exe.getParentDirectory().getParentDirectory().getParentDirectory(); // <app>/Contents/MacOS/<exe>
		juce::ChildProcess open;
		if (open.start(juce::StringArray{"/usr/bin/open", "-n", app.getFullPathName()}))
			open.waitForProcessToFinish(10000);
		quit();
	}

	void timerCallback() override { takeInbox(); }
};

} // namespace

START_JUCE_APPLICATION(App)
