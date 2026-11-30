// What is installed, and where things go. Plugins are installed for every user, where the
// installers put them and where every DAW looks:
//   macOS    AU  /Library/Audio/Plug-Ins/Components/<plugin>.component
//            VST3 /Library/Audio/Plug-Ins/VST3/<plugin>.vst3
//            App /Applications/<plugin>.app
//   Windows  VST3 C:\Program Files\Common Files\VST3\<plugin>.vst3
//            App C:\Program Files\Lemus\<plugin>\<plugin>.exe (with the licence and notices)
// On Linux they go in the user's own folders, where DAWs look too, so nothing asks for a password:
//   Linux    VST3 ~/.vst3/<plugin>.vst3
//            LV2  ~/.lv2/<plugin>.lv2
//            App ~/.local/share/Lemus/<plugin>/<plugin> (with the licence, notices and readme), and
//                ~/.local/share/applications/org.lemusdev.<plugin>.desktop for the menus
// On macOS a copy in the user's own ~/Library/Audio/Plug-Ins (a development build, or one copied
// there by hand) isn't the manager's, but it's reported: a DAW may load it instead.
#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace lemus::manager {

enum class Format { AU, VST3, App, LV2 }; // LV2 on Linux only
juce::String nameOf(Format);
// The formats there are on this system, the app only if the plugin has one.
std::vector<Format> formatsHere(bool standalone);

struct Places {
	juce::File au, vst3, apps; // for every user (no AU on Windows or Linux; on Linux the user's own)
	juce::File lv2;             // Linux only
	juce::File userAu, userVst3; // the user's own (macOS only)
	juce::File startMenu;       // Windows: the Start menu's Lemus folder; Linux: the menus' folder
	juce::File pluginFolder() const; // the folder the footer shows
};
// Under `root` instead of the system's own folders, as for tests and --root (empty to stop).
void setRoot(const juce::File &root);
juce::File root();
Places places();

// Where a format's copy of a plugin goes.
juce::File bundleOf(const Places &, Format, const juce::String &plugin);
// Its app's entry in the menus (Windows: a Start menu shortcut; Linux: a .desktop file), or none.
juce::File linkOf(const Places &, const juce::String &plugin);

struct Copy {
	Format format;
	juce::File file;
	juce::String version; // as the copy says, or empty
};

struct Install {
	std::vector<Copy> copies;     // for every user: the manager's
	std::vector<Copy> userCopies; // in the user's own folders
	bool installed() const { return !copies.empty(); }
	bool has(Format) const;
	std::vector<Format> formats() const;
	// The installed version: the oldest of the copies (so a half-finished update still shows).
	juce::String version() const;
};
Install scan(const juce::String &plugin);

// A copy's version: CFBundleShortVersionString in a macOS bundle's Info.plist; a Windows or Linux
// VST3's Contents/Resources/moduleinfo.json; a Windows exe's version info; an LV2's doap:revision
// in its dsp.ttl; a Linux app's readme beside it, which starts "<plugin> <version> for Linux".
juce::String versionOf(const juce::File &copy, Format);
// The "Version" in a moduleinfo.json's text (JSON5: trailing commas, so not juce::JSON).
juce::String moduleInfoVersion(const juce::String &text);
// CFBundleShortVersionString in an Info.plist's text (XML).
juce::String plistVersion(const juce::String &text);
// The doap:revision in an LV2 dsp.ttl's text.
juce::String ttlVersion(const juce::String &text);
// The version in a Linux release readme's first line, "<plugin> <version> for Linux".
juce::String readmeVersion(const juce::String &text, const juce::String &plugin);

} // namespace lemus::manager
