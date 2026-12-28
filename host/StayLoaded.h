// Keeps the plugin's code in memory once its window has been open (Windows).
#pragma once

namespace lemus {

// On Windows a program that reads windows (a screen reader, a remote-control or test tool) keeps hold of the
// panel's parts after the window has closed, and Windows calls them again when it lets go. A DAW that deletes
// a plugin's last instance unloads its code, and that call then runs into memory that isn't there: a crash in
// the DAW, sometimes seconds later. With the code kept, the call finds it. Nothing on the other platforms.
void stayLoaded();

} // namespace lemus
