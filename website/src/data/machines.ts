// One entry per released plugin. The home page's plugin table, the nav, the download links and
// /latest.json (the plugins' update check) are built from this list.

export interface Release {
  version: string; // the plugin's own (its lemus_plugin() VERSION in the repo)
  tag: string; // the release's tag in lemus-dev/lemus: <slug>-v<version>; v<version> up to 0.2.0, when every plugin shared one version
  stage?: 'alpha' | 'beta'; // a pre-release: shown next to the version, with the unsigned-installer warning
  mac: string; // installer file names, attached to the GitHub release (see assetOf)
  windows: string;
  linux?: string; // releases since Linux came (2026-12-01); a release without one has no Linux download
}

// What a version changed, for its GitHub release and the plugin's what's-new window (via
// /latest.json). Short lines, newest version first; the next version's can go in before it ships.
export interface Change {
  version: string;
  notes: string[];
}

export interface Machine {
  slug: string; // the plugin's name, and its page: /<slug>
  emulates: string;
  year: number;
  type: string;
  status: 'working' | 'preliminary';
  withoutRom: 'voice' | 'none' | 'not-needed'; // not-needed: a circuit with no ROM at all
  standalone?: boolean; // ships a standalone app (default true)
  keywords: string; // extra words the plugin search matches
  nav: boolean; // listed in the header
  release: Release | null; // null: not downloadable yet, links go to /download
  changes: Change[];
}

export const machines: Machine[] = [
  {
    slug: 'ro-mono-303',
    emulates: 'Roland TB-303 Bass Line',
    year: 1981,
    type: 'mono synth',
    status: 'working',
    withoutRom: 'voice',
    keywords: '303 bass acid sequencer roland',
    nav: true,
    release: { version: '0.5.2', tag: 'ro-mono-303-v0.5.2', stage: 'beta', mac: 'ro-mono-303-0.5.2-mac.pkg', windows: 'ro-mono-303-0.5.2-windows.zip', linux: 'ro-mono-303-0.5.2-linux.tar.gz' },
    changes: [
      {
        version: '0.5.2',
        notes: [
          'With SYNC on HOST, the pattern keeps its place when the tempo changes inside a loop. It could play some wrong steps in Reaper.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.5.1',
        notes: [
          "KT in the UNIT list is now called Kai Tracid, because that's whose TB-303 it is.",
          'Pick it and the panel looks like that unit too, with blue LEDs, the tracid sticker and no cap on TUNING.',
          'Kai set its TM3 and VR3 CUT OFF by ear next to the real one, so it comes out brighter around the middle of CUT OFF. Projects saved with KT keep the settings they had.',
        ],
      },
      {
        version: '0.5.0',
        notes: [
          'CUT OFF opens from the very start of its turn, as on real units. It used to do nothing until about 2.',
          'Projects saved with Factory in 0.4 keep their sound, and UNIT shows them as Factory v3.',
          'KT matches its unit more closely, from new recordings of it with CUT OFF and ENV MOD at every number from 0 to 10.',
          'The envelope works like the real circuit now, so in a run of notes the filter opens a little further than on the first note after a rest.',
          'With CUT OFF, ENV MOD and ACCENT all turned up, the filter opens as far as the real circuit does. It used to stop up to 5 semitones short.',
          'With RESONANCE part way up, notes start a little brighter, as on real units.',
          'We fitted every unit under UNIT again to the new voice, so a project that uses one will sound a little different.',
          "AV isn't in the UNIT list any more, because we only had three recordings to fit it to. Projects saved with it still open with it.",
          "Din Sync's square wave is a little narrower, as on its unit, so its upper harmonics no longer stand out.",
          "AV-RE303's square wave changes shape with the note as on its unit: a little narrower on low notes, a little wider on high ones.",
          "VOLUME's power switch works like the real one. The knob stops at the bottom of its turn, and you pull it a little further to switch the 303 off, or back on.",
          'Switched on, the 303 takes about two thirds of a second to start, like a real one.',
          'The knobs and selectors have their real shapes, cut flat on the pointer side.',
          'The panel lettering is even now. The same letter used to come out wider in some places than in others.',
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off.",
        ],
      },
      {
        version: '0.4.1',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.4.0',
        notes: [
          'Accents hit as hard at full VOLUME as they do lower down. They used to flatten a bit with VOLUME all the way up.',
          'ACCENT keeps rising to the top of its turn, as on real units. It used to top out at about 8 and a half.',
          'Full RESONANCE rings a little less long, as on real units.',
          'Notes start with the faint click real 303s have.',
          'SERVICE has UNIT, where you pick which 303 is on the bench: Factory, or one of five measured units (four TB-303s and an RE-303), each fitted to recordings of it. WHAT DIFFERS lists the parts it has off Factory.',
          'Projects saved with an earlier version keep their sound, and UNIT shows them as Factory v1 or v2.',
          'The numerals in TRACK/PATT.GROUP sit in the gaps in their bracket lines, as on the unit.',
          'An open window uses less CPU, because the panel only redraws what changed.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.3.1',
        notes: [
          'With Sync to Host on, a start that reaches the 303 a little past a 16th, as it can in Logic with plug-in latency compensation on, plays from that 16th and catches up at once. 0.3.0 waited for the next 16th, so the whole pattern came a 16th late.',
        ],
      },
      {
        version: '0.3.0',
        notes: [
          'A new voice, closer to recordings of five real units.',
          'The knobs act as they do on real 303s: CUT OFF, RESONANCE, ENV MOD and ACCENT do almost nothing for the first fifth of their turn.',
          'ACCENT is within about 1.5 dB of the real units (it was up to 4 dB short above half), and its sweep no longer shoots too high with RESONANCE up.',
          'ENV MOD no longer opens the filter too far at low settings.',
          "The resonance's whistle near the top of the range is as loud as on real 303s (it was a few dB louder).",
          'Notes carry the faint hiss of a real 303.',
          "With Sync to Host on, every start is on the DAW's grid. About every other start used to run the whole pattern one sync clock late (20 ms at 125 BPM).",
          'Bitwig: the sequencer no longer stops when its track is soloed but not selected.',
          'It ships calibrated as the service notes say: TM3 at 2 ms, full CUT OFF at 2.3 kHz. TM3 and VR3 CUT OFF in SERVICE set it to your own unit.',
          'Projects saved with 0.2.8 or earlier keep their sound.',
          "About credits the recordings it's fitted to.",
        ],
      },
      {
        version: '0.2.8',
        notes: [
          'The knobs now read to two decimals in the DAW, fine enough to tune by.',
          'If you let go of a note while the DAW had the plugin bypassed, it no longer keeps sounding after the bypass ends.',
        ],
      },
      {
        version: '0.2.7',
        notes: [
          "CUT OFF MAX has moved from the bottom bar into SERVICE. It's now the PARTS row VR3 CUT OFF under the trimmers, the pot whose law sets how high full CUT OFF reaches (1.2 to 3 kHz). Sessions keep their setting.",
          "The row marks the printed parts' 2.2 kHz with a tick and the measured unit's 1.35 kHz with a caret. A double-click goes back to 2.3 kHz, a typical unit's.",
          'Closing the window while About, State or ROMs is open no longer crashes the AU, as it could in Logic.',
          'At small window sizes the resize corner no longer covers the ? button.',
        ],
      },
      {
        version: '0.2.6',
        notes: [
          "With Sync to Host on, the pattern now lands on the DAW's grid in playback and bounces: the plugin reports the firmware's 1.6 ms lag behind the clock as its latency, so the DAW takes it off. MIDI notes are held back to match.",
        ],
      },
      {
        version: '0.2.5',
        notes: [
          'A reopened song keeps its selected pattern. Sessions now save and load the whole unit, CPU included, instead of starting it as at power-on; only the POWER switch does that. Songs saved with earlier versions reopen on their pattern too.',
        ],
      },
      {
        version: '0.2.4',
        notes: [
          'Computer keys by place now work in the plugin: 0.2.3 had left them out of the build, so German (QWERTZ) and French (AZERTY) keyboards still played the keys by their labels.',
          'A few rare circuit solves that could stop short (the square shaper, two envelope diodes, the VCA near silence) now always finish. No audible change.',
        ],
      },
      {
        version: '0.2.3',
        notes: [
          'Computer keys go by place, as on a US keyboard: on a German (QWERTZ) or French (AZERTY) keyboard the note, function and mode keys sit where the key list shows them.',
          'Command (Ctrl on Windows) with a key now goes on to the DAW instead of pressing a panel key.',
        ],
      },
      {
        version: '0.2.2',
        notes: ['Windows: built with JUCE 8.0.15, which fixes window drawing that could stop the host taking mouse clicks (seen with ro-drums-909 in Ableton Live).'],
      },
      {
        version: '0.2.1',
        notes: [
          "The ROM folder is per plugin: choosing one here no longer changes another plugin's.",
          'Until a plugin has found its ROMs or artwork, it uses the last folder chosen in any plugin.',
          'Artwork can be named after the plugin, anywhere in the ROM folder: ro-mono-303-maker.svg or .png. artwork/tb303/ still works.',
        ],
      },
      {
        version: '0.2.0',
        notes: [
          'State in the top bar has Reset…: the instance as a new one, every control and SERVICE trim at its default.',
          'FACTORY TRIM is gone from SERVICE: State, Reset… puts the trims back.',
          'A key held down by a right-click stays down when its computer key is let go.',
          'Every button in the top bar has a tooltip.',
          'The ROM prompt says what the CPU ROM holds, and what the 303 keeps and loses without it.',
          'BETA next to the name in the top bar.',
        ],
      },
      {
        version: '0.1.5',
        notes: [
          'Artwork: an SVG or PNG of your own for each place on the panel (maker, name, model, tagline), in artwork/tb303/ in the ROM folder, drawn as it looks. A tb303.svg still works.',
          'ROMs in the top bar shows the ROM folder, the CPU ROM and the artwork with their full paths, and changes or rescans the folder. In voice mode it is Add CPU ROM….',
          'State in the top bar saves the instance to a file and loads one, the standalone app\'s saved states too.',
          'MIDI: a note overlapping one of the same pitch slides into it instead of cutting it, and with the sustain pedal down every note slides.',
          'The Mac installer runs on macOS 11 and later again: 0.1.0 to 0.1.4 needed the newest macOS.',
          'About links to the forum, lemus.discourse.group.',
          'No blank tb303.svg is written into the ROM folder any more, and an untouched one is taken out.',
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "From this version on, a new release shows what's new in a window: Download, Remind me later (a week) or Skip this version.",
          'About shows the ROM folder in use, with a link that opens it.',
          'After Locate ROM, the bar says which folder the ROM went into.',
          'Changing the ROM folder removes the old folder\'s tb303.svg if it is still the untouched blank.',
          'The status bar names a panel key held down by a right-click. FUNCTION does nothing while TAP is held, as on the TB-303.',
        ],
      },
      {
        version: '0.1.3',
        notes: ['The installers include the AGPLv3 (LICENSE.txt) and NOTICES.txt; the About box names the licence and links the source.'],
      },
      {
        version: '0.1.2',
        notes: [
          'No CLEAR MEMORY in the bar.',
          "A right-click holds a panel key down until it's clicked again.",
          'The ROM prompt comes back if the ROM goes missing.',
        ],
      },
    ],
  },
  {
    slug: 'ro-drums-909',
    emulates: 'Roland TR-909 Rhythm Composer',
    year: 1984,
    type: 'drum machine',
    status: 'working',
    withoutRom: 'voice',
    keywords: '909 drums drum machine rhythm composer roland',
    nav: true,
    release: { version: '0.2.17', tag: 'ro-drums-909-v0.2.17', stage: 'beta', mac: 'ro-drums-909-0.2.17-mac.pkg', windows: 'ro-drums-909-0.2.17-windows.zip', linux: 'ro-drums-909-0.2.17-linux.tar.gz' },
    changes: [
      {
        version: '0.2.17',
        notes: [
          "With SYNC on HOST, a pattern always starts from step 1 on your DAW's next bar, so if you press Play in the middle of a bar you'll hear nothing until the next one. It used to carry on from where it stopped, and often came in late.",
          'In Track Play, a loop in your DAW goes back to the start of the loop. The track used to play on instead.',
          'Playing past the end of the track no longer stops the 909 after one step at every Play that follows.',
          'Patterns start straight away past bar 1024. The 909 was silent for up to 30 seconds there.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.2.16',
        notes: [
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off.",
          'TEMPO MODE stays where you set it in the standalone app, so with it on MIDI the 909 follows the clock from your MIDI input.',
        ],
      },
      {
        version: '0.2.15',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.2.14',
        notes: [
          'An open window uses less CPU, because the panel only redraws what changed.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.2.13',
        notes: [
          'Bitwig: the sequencer no longer stops when its track is soloed but not selected.',
        ],
      },
      {
        version: '0.2.12',
        notes: [
          "Notes no longer go missing now and then, or turn into a stray extra hit, when the DAW sends several at once. About one note in 1,200 of a busy part went missing, sometimes the kick on a loop's first beat.",
          "Logic and GarageBand no longer hold the 909's start back about 130 ms. They send tuning data at every Play, and it no longer reaches the 909's program.",
          "In track play with SYNC on HOST, starting the DAW mid-song after a Stop now plays from the DAW's position. Before, about half of those starts missed it.",
          "Everything now runs on the DAW's audio thread. The plugin's own worker threads are gone, because the DAW doesn't treat them as audio work and they could miss their deadlines.",
          'A busy kit takes about 8 % less CPU, and moving BD PITCH costs a ninth of what it did.',
        ],
      },
      {
        version: '0.2.11',
        notes: [
          'With SYNC on HOST, a start that reaches the 909 a little past a 16th, as it can in Logic with plug-in latency compensation on, now plays from that 16th and catches up at once. Before, it waited for the next 16th, so the whole pattern came a 16th late.',
          'Closing the window while About, State or ROMs is open no longer crashes the AU, as it could in Logic.',
          'Another plugin that switches the host to decimal commas (a German setting, say) no longer makes it go silent or crash.',
          'At small window sizes the resize corner no longer covers the ? button.',
        ],
      },
      {
        version: '0.2.10',
        notes: [
          'A session now reopens the 909 as you left it: pattern play or track play, the pattern or track, and the MIDI channels set on the panel. Before, it always came back on track 1. Sessions saved with 0.2.9 or earlier still open on track 1.',
          "With SYNC on HOST, playing or bouncing right after a project opens now starts on the grid. Before, the 909 could start a 16th late and stay late (two 16ths with large buffers), as in Logic's Bounce in Place.",
          'Play and Stop before the first step no longer leaves the next start playing one step and stopping.',
        ],
      },
      {
        version: '0.2.9',
        notes: [
          "SERVICE's CIRCUIT is now three ages, each with every part as it then was. EARLY (SN 360100-371499): the kick's softer attack and shorter TUNE range, louder and brighter hats and cymbals, a softer rim shot ring and tom attack. MIDDLE (371500-381499): as EARLY with the kick's full attack. LATE (426700 up): the measured unit, the default.",
          'A session saved with a serial between the ages plays on as it was until an age is picked.',
        ],
      },
      {
        version: '0.2.8',
        notes: ["SERVICE's PARTS row marks both values: a tick at the printed part, a caret at the measured unit's."],
      },
      {
        version: '0.2.7',
        notes: [
          'BD pitch, in SERVICE under PARTS: where the kick settles, which differs from 909 to 909 more than anything else in it. It goes from the measured unit\'s 49.35 Hz, the default and the sound so far, to 54.19 Hz with the printed C14 and R27; two other units settle at 52.3-52.7 Hz.',
          "In SERVICE, a part under the mouse is ringed on the board and the scope's caption says what it does. A dot on SERVICE shows TM or a part moved off the unit's own.",
        ],
      },
      {
        version: '0.2.6',
        notes: [
          "With SYNC on HOST, the patterns now land on the DAW's grid in playback and bounces: the plugin reports the firmware's 3.2 ms lag behind the MIDI clock as its latency, so the DAW takes it off. MIDI notes are held back 1.4 ms to match (the firmware takes the rest).",
        ],
      },
      {
        version: '0.2.5',
        notes: [
          "With SYNC on HOST and the DAW's loop on, the 909 now plays every pass of the loop. Before, it stopped at the loop's end and stayed silent.",
          'Clicking elsewhere on the timeline while playing now picks the pattern up there, in time.',
          'A start from a pre-roll, or from between two 16ths, now lands in step with the DAW.',
        ],
      },
      {
        version: '0.2.4',
        notes: [
          'Computer keys by place now work in the plugin: 0.2.3 had left them out of the build, so German (QWERTZ) and French (AZERTY) keyboards still played the keys by their labels.',
          'Fixed: rare mistimed tom and clap transients on fast retriggers (rolls, flams, a tom hit while one still rings).',
        ],
      },
      {
        version: '0.2.3',
        notes: [
          'Computer keys go by place, as on a US keyboard: on a German (QWERTZ) or French (AZERTY) keyboard the step, track and function keys sit where the key list shows them.',
          "With the computer's Shift (SHIFT) held, the number keys now press steps 1-8, as Q to I press 9-16.",
          'Command (Ctrl on Windows) with a key now goes on to the DAW instead of pressing a panel key.',
        ],
      },
      {
        version: '0.2.2',
        notes: ["Windows: in Ableton Live the window could stop taking mouse clicks, and Live's with it. Built with JUCE 8.0.15, which fixes the window drawing behind it."],
      },
      {
        version: '0.2.1',
        notes: [
          "The ROM folder is per plugin: choosing one here no longer changes another plugin's.",
          'Until a plugin has found its ROMs or artwork, it uses the last folder chosen in any plugin.',
          'Artwork can be named after the plugin, anywhere in the ROM folder: ro-drums-909-maker.svg or .png. artwork/tr909/ still works.',
        ],
      },
      { version: '0.2.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ro-drums-808',
    emulates: 'Roland TR-808 Rhythm Composer',
    year: 1980,
    type: 'drum machine',
    status: 'working',
    withoutRom: 'voice',
    keywords: '808 drums drum machine rhythm composer roland',
    nav: true,
    release: { version: '0.1.15', tag: 'ro-drums-808-v0.1.15', stage: 'beta', mac: 'ro-drums-808-0.1.15-mac.pkg', windows: 'ro-drums-808-0.1.15-windows.zip', linux: 'ro-drums-808-0.1.15-linux.tar.gz' },
    changes: [
      {
        version: '0.1.15',
        notes: [
          "With SYNC on HOST, the 808 stays on your DAW's 16ths when you loop or click somewhere else in the song. It used to come in off the beat.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.14',
        notes: [
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off.",
        ],
      },
      {
        version: '0.1.13',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.12',
        notes: [
          'An open window uses less CPU, because the panel only redraws what changed.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.11',
        notes: [
          'Bitwig: the sequencer no longer stops when its track is soloed but not selected.',
          'With SYNC on HOST, a start that reaches the 808 a little past a 16th, as it can in Logic with plug-in latency compensation on, plays from that 16th and catches up at once. Before, about three such starts in four ran the whole rhythm one sync clock late (21 ms at 120 BPM).',
        ],
      },
      {
        version: '0.1.10',
        notes: [
          "Everything now runs on the DAW's audio thread. The plugin's own worker threads are gone, because the DAW doesn't treat them as audio work and they could miss their deadlines.",
          'The knobs read to two decimals, and typing a value for TEMPO or FINE sets it. Before, a typed 5 sent them to the top.',
        ],
      },
      {
        version: '0.1.9',
        notes: [
          'Closing the window while About, State or ROMs is open no longer crashes the AU, as it could in Logic.',
          'Another plugin that switches the host to decimal commas (a German setting, say) no longer makes it go silent or crash.',
          'At small window sizes the resize corner no longer covers the ? button.',
        ],
      },
      {
        version: '0.1.8',
        notes: ["SERVICE's CIRCUIT is now EARLY or LATE: an early unit, with the snare and clap as first drawn (the high snare), or the measured unit. Side by side, the other production changes can't be heard. A session saved with another unit plays on as it was until one is picked."],
      },
      {
        version: '0.1.7',
        notes: ["SERVICE's PARTS row marks both values: a tick at the printed 500k, a caret at the measured unit's 585k."],
      },
      {
        version: '0.1.6',
        notes: [
          "The kick's DECAY pot, VR6, is now the printed 500k: at full DECAY the kick falls to a tenth in 0.80 s, the service notes' figure, and kicks landing on each other's ring keep their level (0.3 dB apart at 120 BPM, was 7). Sessions saved before keep their sound.",
          "BD decay, in SERVICE under PARTS: VR6 from the printed 500k up to the measured unit's 585k (1.19 s). Under the mouse the pot is ringed on the board and the scope's caption says what it does. A dot on SERVICE shows a trimmer or the part moved off the unit's own.",
        ],
      },
      {
        version: '0.1.5',
        notes: [
          "With SYNC on HOST, the rhythm now lands on the DAW's grid in playback and bounces: the plugin reports the 4 ms its steps came after the grid as its latency, so the DAW takes it off. MIDI notes are held back to match.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          'A reopened song keeps the rhythm picked in MANUAL PLAY. Sessions now save and load the whole unit, CPU included, instead of starting it as at power-on; only the POWER switch does that. Songs saved with 0.1.3 and before start fresh once more.',
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'Computer keys by place now work in the plugin: 0.1.2 had left them out of the build, so German (QWERTZ) and French (AZERTY) keyboards still played the keys by their labels.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'Computer keys go by place, as on a US keyboard: on a German (QWERTZ) or French (AZERTY) keyboard the step keys sit where the key list shows them.',
          'Command (Ctrl on Windows) with a key now goes on to the DAW instead of pressing a panel key.',
        ],
      },
      {
        version: '0.1.1',
        notes: ['Windows: built with JUCE 8.0.15, which fixes window drawing that could stop the host taking mouse clicks (seen with ro-drums-909 in Ableton Live).'],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ac-digital-vc',
    emulates: 'Access Virus C',
    year: 2002,
    type: 'virtual analog synth',
    status: 'working',
    withoutRom: 'none',
    keywords: 'virus c access virtual analog va synth dsp osirus',
    nav: true,
    release: { version: '0.1.9', tag: 'ac-digital-vc-v0.1.9', stage: 'beta', mac: 'ac-digital-vc-0.1.9-mac.pkg', windows: 'ac-digital-vc-0.1.9-windows.zip', linux: 'ac-digital-vc-0.1.9-linux.tar.gz' },
    changes: [
      {
        version: '0.1.9',
        notes: [
          "There's a SYNC button on the bar, and it's on in a new instance. It sends your DAW's tempo to the Virus C, so the arpeggiator, the clocked LFOs and the clocked delay follow it. Projects you saved before this version open with SYNC off, so they sound the same.",
        ],
      },
      {
        version: '0.1.8',
        notes: [
          'With MIDI ARPEGGIATOR SEND on, all of the arpeggio reaches your DAW. Only the first note used to, and it hung.',
          'MIDI OUT no longer sends your DAW wrong notes when a clock lands in the middle of one.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
          "Windows: saving a project while the DAW's audio was off could freeze the DAW for several seconds, and that's fixed too.",
        ],
      },
      {
        version: '0.1.7',
        notes: [
          'You can play your own audio into the Virus in the standalone app. Click EXT IN on the bar, and pick the input in Options.',
          'Programs you send with MIDI DUMP TX reach your DAW now. They used to get lost.',
          'In a DAW, EXT IN on the bar lights once sound comes in on the side-chain, and the cables on the rear only show then.',
        ],
      },
      {
        version: '0.1.6',
        notes: [
          "The display's dots come out the same size at every window size and screen scale. Before, some were one pixel wide and others two, so the text was harder to read.",
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.5',
        notes: [
          'POWER boots the firmware in real time, so it takes about 7 seconds to come back on. It used to come straight back on.',
          'An open window uses less CPU, because the panel only redraws what changed.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.4',
        notes: [
          'Bitwig: an arpeggio on HOLD no longer stops when its track is soloed but not selected.',
          "Logic and GarageBand send a tuning dump at every Play, and it held the first note back about 130 ms. System exclusive that isn't Access's now stays out of the firmware.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'The first move of EFFECTS TYPE/MIX, Delay Time and a few others no longer clicks. The emulated DSP compiled new code on the audio thread right then, and now it does that while a new instance starts, which takes about 7 seconds instead of 3.',
          'If you let go of a note while the DAW had the plugin bypassed, it no longer keeps sounding after the bypass ends.',
          "The display's dots are sharp at every size. At 100 % and 125 % and in resized windows they used to blur into uneven greys.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'An offline bounce right after loading no longer starts silent (thanks to Marcus Horndt).',
          'Saving in the first seconds after loading now keeps the banks.',
          "The panel's print sizes and alignment are closer to the unit's, and SATURATION and DEMO are readable.",
          'Closing the window while About, State or ROMs is open no longer crashes the AU, as it could in Logic.',
          'At small window sizes the resize corner no longer covers the ? button.',
        ],
      },
      {
        version: '0.1.1',
        notes: ['Windows: built with JUCE 8.0.15, which fixes window drawing that could stop the host taking mouse clicks (seen with ro-drums-909 in Ableton Live).'],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'al-fx-quadgt',
    emulates: 'Alesis QuadraVerb GT',
    year: 1991,
    type: 'guitar preamp and multi-effects',
    status: 'working',
    withoutRom: 'none',
    keywords: 'quadraverb quadgt gt alesis guitar preamp amp distortion overdrive cabinet reverb delay chorus multi effects',
    nav: true,
    release: { version: '0.1.8', tag: 'al-fx-quadgt-v0.1.8', stage: 'beta', mac: 'al-fx-quadgt-0.1.8-mac.pkg', windows: 'al-fx-quadgt-0.1.8-windows.zip', linux: 'al-fx-quadgt-0.1.8-linux.tar.gz' },
    changes: [
      {
        version: '0.1.8',
        notes: [
          'It no longer uses a burst of CPU each time the sound stops, which could crackle with a small buffer.',
          'MIDI OUT no longer sends your DAW wrong notes when a clock lands in the middle of one.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
          "Windows: saving a project while the DAW's audio was off could freeze the DAW for several seconds, and that's fixed too.",
        ],
      },
      {
        version: '0.1.7',
        notes: [
          'A dump of all the programs reaches your DAW now. Anything over 4 KB used to get lost.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
        ],
      },
      {
        version: '0.1.6',
        notes: [
          "The display's dots come out the same size at every window size and screen scale. Before, some were one pixel wide and others two, so the text was harder to read.",
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.5',
        notes: [
          'POWER boots the firmware in real time, so it takes about 3 seconds to come back on. It used to come straight back on.',
          'An open window uses less CPU, because the panel only redraws what changed.',
          'A white PNG as your own artwork comes out white. It used to come out dark grey.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.4',
        notes: [
          'On Windows it no longer goes silent for good after about 12 hours running at 48 kHz (6 at 96 kHz).',
          "The display's dots are sharp at every size. At 100 % and 125 % and in resized windows they used to blur into uneven greys.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "There's no HISS setting any more, so the parts' own noise is always on, as on the unit. Sessions saved with HISS off load with the hiss.",
          'An offline bounce right after loading no longer starts silent.',
          'The latency it reports is right at every sample rate. Before, it was only right at 48 kHz.',
          "A bad (NaN) input no longer leaves it silent until it's reloaded.",
          'Saving the project no longer stalls the host for half a second.',
          'Another plugin that switches the host to decimal commas no longer makes POWER or State › Reset crash it.',
          'Closing the window while About, State or ROMs is open no longer crashes the AU, as it could in Logic.',
          'At small window sizes the resize corner no longer covers the ? button.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'The key list (?) was unreadable: the panel is too short for it in one column. It now shows in two.',
          'On a mono track it now takes mono in, stereo out, the manual\'s "Mono In, Stereo Out". Mono in, mono out gives both outputs mixed, as the unit does with one output jack plugged in; it gave the right output alone.',
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Firmware v1.00 (qvgtv100.bin) works too, when v1.03 isn\'t in the ROM folder: the first factory set. A session keeps the memory of the firmware it was saved with; opened with the other, the unit starts with that firmware\'s factory programs and the session keeps the saved memory for later.',
          'The older hd44780_a00.bin many ROM sets have, drawn from the datasheet (CRC 01d108e2), is taken too, with its six wrong characters corrected. It was reported as not found.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ro-mono-101',
    emulates: 'Roland SH-101',
    year: 1982,
    type: 'mono synth',
    status: 'working',
    withoutRom: 'voice',
    keywords: '101 sh101 sh-101 mono synth bass lead arpeggio sequencer roland',
    nav: true,
    release: { version: '0.1.12', tag: 'ro-mono-101-v0.1.12', stage: 'beta', mac: 'ro-mono-101-0.1.12-mac.pkg', windows: 'ro-mono-101-0.1.12-windows.zip', linux: 'ro-mono-101-0.1.12-linux.tar.gz' },
    changes: [
      {
        version: '0.1.12',
        notes: [
          'The panel lettering has the right size and width now, so letters no longer look stretched and labels like AUTO and OFF no longer touch.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.11',
        notes: [
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off, so the arpeggio and sequencer run instead of waiting.",
        ],
      },
      {
        version: '0.1.10',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.9',
        notes: [
          'About 11 dB louder, in line with our newer plugins: the default sound sits at about -18 dBFS.',
          'Projects saved with an earlier version keep their old level.',
        ],
      },
      {
        version: '0.1.8',
        notes: [
          'An open window uses less CPU, because the panel only redraws what changed.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.7',
        notes: [
          'Bitwig: the sequencer and arpeggio no longer stop when the track is soloed but not selected.',
          'With Sync to Host on, a start that reaches the 101 a little past a step, as it can in Logic with plug-in latency compensation on, plays that step at once. Before, it waited for the next step, so the arpeggio and sequence came a step late.',
        ],
      },
      {
        version: '0.1.6',
        notes: [
          'The sliders and TUNE read to two decimals, and typing a value for TUNE sets it. Before, a typed 1 sent it to the top.',
          'If you let go of a note while the DAW had the plugin bypassed, it no longer keeps sounding after the bypass ends.',
        ],
      },
      {
        version: '0.1.5',
        notes: [
          'Closing the window while About, State or ROMs is open no longer crashes the AU, as it could in Logic.',
          'At small window sizes the resize corner no longer covers the ? button.',
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "With Sync to Host on, the arpeggio and sequence now land within about 1.4 ms of the DAW's grid in playback and bounces (the arpeggio just before, the sequence just after: the firmware steps them a CPU loop apart): the plugin reports 3.5 ms of firmware lag with its latency. MIDI notes are held back to match.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'A reopened song keeps ARPEGGIO, HOLD and the held keys. Sessions now save and load the whole unit instead of starting it as at power-on; only POWER does that. A held arpeggio with Sync to Host off plays as soon as the song opens, as a 101 left on would. Songs saved with 0.1.2 and before start fresh once more.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'Computer keys by place now work in the plugin: 0.1.1 had left them out of the build, so German (QWERTZ) and French (AZERTY) keyboards still played the keys by their labels.',
          "Fixed: FREQ near the top with RES high made white noise instead of the filter's whistle.",
          "FREQ's top range now matches real units: at FREQ 10 the filter self-oscillates around 14.7 kHz (it was 28 kHz), and above about FREQ 8 it sits up to an octave lower. Sessions saved with FREQ high sound darker; move FREQ up for the old brightness.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Computer keys go by place, as on a US keyboard: on a German (QWERTZ) or French (AZERTY) keyboard the note keys and Z X (octave) sit where the key list shows them.',
          'Command (Ctrl on Windows) with a key now goes on to the DAW instead of pressing a panel key.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'pr-dist-r',
    emulates: 'ProCo RAT',
    year: 1984,
    type: 'distortion pedal',
    status: 'working',
    withoutRom: 'not-needed',
    standalone: false,
    keywords: 'rat proco pro co distortion pedal white face lm308 guitar 303 acid fuzz overdrive effect',
    nav: true,
    release: { version: '0.1.5', tag: 'pr-dist-r-v0.1.5', stage: 'beta', mac: 'pr-dist-r-0.1.5-mac.pkg', windows: 'pr-dist-r-0.1.5-windows.zip', linux: 'pr-dist-r-0.1.5-linux.tar.gz' },
    changes: [
      {
        version: '0.1.5',
        notes: [
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'A white PNG as your own artwork comes out white. It used to come out dark grey.',
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'Now on Linux, as a VST3 and an LV2.',
          "The footswitch looks like the real one, with the bright chrome ring round the plunger and the nut's knurled edge, and it goes down while you hold it.",
          'The knob pointers start near the centre, as on the pedal, and the shadow under the pedal no longer runs past its right side.',
          'INPUT is the same slider as on the other plugins, so a click sets it where you click.',
          'DISTORTION, FILTER and VOLUME read to two decimals.',
          "The ? list no longer mentions keys the pedal doesn't have.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Closing the window while About, State or ROMs is open no longer crashes the AU, as it could in Logic.',
          'At small window sizes the resize corner no longer covers the ? button.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ob-poly-xp',
    emulates: 'Oberheim Xpander',
    year: 1984,
    type: 'poly synth module',
    status: 'working',
    withoutRom: 'none',
    keywords: 'xpander oberheim matrix-12 matrix 12 poly polyphonic analog six voice module cem3372 cem3374 filter modes fm modulation',
    nav: true,
    release: { version: '0.1.6', tag: 'ob-poly-xp-v0.1.6', stage: 'beta', mac: 'ob-poly-xp-0.1.6-mac.pkg', windows: 'ob-poly-xp-0.1.6-windows.zip', linux: 'ob-poly-xp-0.1.6-linux.tar.gz' },
    changes: [
      {
        version: '0.1.6',
        notes: [
          'A project saved in the first few seconds of its very first start no longer opens silent.',
          'Your first export no longer comes out silent if the Xpander has never run on that computer before.',
          'The single outs play in DAWs that open them in stereo. They used to stay silent there.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.5',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          'About 23 dB louder, in line with our newer plugins: a chord on patch 00 sits at about -18 dBFS.',
          'Projects saved with an earlier version keep their old level.',
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "Logic and GarageBand send a tuning dump at every Play, and it held the first note back about 130 ms. It doesn't any more.",
          'POWER boots the firmware in real time, so it takes about 2 seconds to come back on. It used to come straight back on.',
          'A white PNG as your own artwork comes out white. It used to come out dark grey.',
          'When ROMs are missing, the list of what it needs scrolls, so you can see all of them.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'If you let go of a note while the DAW had the plugin bypassed, it no longer keeps sounding after the bypass ends.',
          'Its busiest moments take about 12 % less CPU, and the sound is the same to the bit.',
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Closing the window while About, State or ROMs is open no longer crashes the AU, as it could in Logic.',
          'At small window sizes the resize corner no longer covers the ? button.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'no-mono-bsr',
    emulates: 'Novation Bass Station Rack',
    year: 1995,
    type: 'mono synth module',
    status: 'working',
    withoutRom: 'none',
    keywords: 'bass station rack novation bassstation analogue mono monophonic bass dco 24db 12db filter 1u module mn1880',
    nav: true,
    release: { version: '0.1.7', tag: 'no-mono-bsr-v0.1.7', stage: 'beta', mac: 'no-mono-bsr-0.1.7-mac.pkg', windows: 'no-mono-bsr-0.1.7-windows.zip', linux: 'no-mono-bsr-0.1.7-linux.tar.gz' },
    changes: [
      {
        version: '0.1.7',
        notes: [
          "There's a SYNC button on the bar, and it's on in a new instance. It sends your DAW's tempo to the Bass Station, so the LFO follows it in sounds that have MIDI/LFO CLK on. None of the factory sounds do. Projects you saved before this version open with SYNC off, so they sound the same.",
          "Novation's v1.5 firmware has a bug that can freeze the unit when you press Stop in your DAW, about 1 time in 40 if you're on a sound like that. If it happens, reopen your project as you last saved it.",
        ],
      },
      {
        version: '0.1.6',
        notes: [
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.5',
        notes: [
          'You can play your own audio through the filter in the standalone app. Click FILTER INPUT on the bar, and pick the input in Options.',
          'In a DAW, FILTER INPUT on the bar lights once sound comes in on the side-chain, and the cable on the rear only shows then.',
          'Save All reaches your DAW whole. The end of it used to get cut off.',
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "Logic and GarageBand send a tuning dump at every Play, and it held the first note back about 120 ms. It doesn't any more.",
          'A white PNG as your own artwork comes out white. It used to come out dark grey.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'The knobs read to two decimals, and typing a value sets the knob to it. Before, a typed 5 sent a knob to the top.',
          'If you let go of a note while the DAW had the plugin bypassed, it no longer keeps sounding after the bypass ends.',
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Closing the window while About, State or ROMs is open no longer crashes the AU, as it could in Logic.',
          'Another plugin that switches the host to decimal commas (a German setting, say) no longer makes it go silent or crash.',
          'At small window sizes the resize corner no longer covers the ? button.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ko-mono-20',
    emulates: 'Korg MS-20',
    year: 1978,
    type: 'mono synth',
    status: 'working',
    withoutRom: 'not-needed',
    keywords: 'ms20 ms-20 korg korg35 klm-307 lm13600 rev 1 rev 2 semi-modular patch analogue mono monophonic filter scream esp external signal processor',
    nav: true,
    release: { version: '0.1.7', tag: 'ko-mono-20-v0.1.7', stage: 'beta', mac: 'ko-mono-20-0.1.7-mac.pkg', windows: 'ko-mono-20-0.1.7-windows.zip', linux: 'ko-mono-20-0.1.7-linux.tar.gz' },
    changes: [
      {
        version: '0.1.7',
        notes: [
          'It could keep using CPU after the last note, and now it always goes to sleep.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.6',
        notes: [
          'You can play your own audio into the MS-20 in the standalone app. Click SIGNAL IN on the bar, and pick the input in Options.',
          'In a DAW, SIGNAL IN on the bar lights once sound comes in on the side-chain and its cable is in a jack.',
        ],
      },
      {
        version: '0.1.5',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          'An open window uses less CPU, because the panel only redraws what changed.',
          'A white PNG as your own artwork comes out white. It used to come out dark grey.',
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'With a filter at CUTOFF 10 and PEAK turned up it takes 36-48 % less CPU. The HPF was heavy there even at PEAK 5.',
          'The whistle near 12 kHz and the hiss under the note are gone with a filter at CUTOFF 10 and PEAK 10.',
          'An ordinary note takes about 14 % less CPU, and everything at once about 28 % less.',
          'Both filters at CUTOFF 10 and PEAK 10 at once still take a whole core of a fast Mac, so that patch can still crackle.',
        ],
      },
      { version: '0.1.2', notes: ['Now on Linux, as a VST3, an LV2 and a standalone app.'] },
      {
        version: '0.1.1',
        notes: [
          "It now runs on the DAW's audio thread alone. Its second thread, which the DAW doesn't treat as audio work, could crackle in Logic, with a CPU spike at each note and knob turn.",
          'No more stuck notes when a note-off goes missing, as when you let go of a key while the DAW has the plugin bypassed. Before, the note kept sounding until the plugin was reloaded.',
          "Moving a knob costs 34-62 % less CPU, and a note's start, its costliest moment, about 15 % less.",
          "At CUTOFF 10 with PEAK high, the LPF's scream no longer glitches. The filter runs at a finer step there now, which also makes full CUTOFF and PEAK 40 % cheaper.",
          'The one preset is now named "Default" rather than left blank.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'al-fx-quad',
    emulates: 'Alesis QuadraVerb',
    year: 1989,
    type: 'multi-effects',
    status: 'working',
    withoutRom: 'none',
    keywords: 'quadraverb quadraverb plus quad qv alesis reverb delay chorus flange leslie eq ring modulator resonator sampler multi effects',
    nav: true,
    release: { version: '0.1.5', tag: 'al-fx-quad-v0.1.5', stage: 'beta', mac: 'al-fx-quad-0.1.5-mac.pkg', windows: 'al-fx-quad-0.1.5-windows.zip', linux: 'al-fx-quad-0.1.5-linux.tar.gz' },
    changes: [
      {
        version: '0.1.5',
        notes: [
          'It no longer uses a burst of CPU each time the sound stops, which could crackle with a small buffer.',
          'MIDI OUT no longer sends your DAW wrong notes when a clock lands in the middle of one.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
          "Windows: saving a project while the DAW's audio was off could freeze the DAW for several seconds, and that's fixed too.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          'A dump of all 100 programs reaches your DAW now. Anything over 4 KB used to get lost.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "The display's dots come out the same size at every window size and screen scale. Before, some were one pixel wide and others two, so the text was harder to read.",
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'POWER boots the firmware in real time, so it takes about 3 seconds to come back on. It used to come straight back on.',
          'An open window uses less CPU, because the panel only redraws what changed.',
          'A white PNG as your own artwork comes out white. It used to come out dark grey.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'The rear leaves ALESIS CORPORATION, LOS ANGELES for your own artwork, as it does the logo.',
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'INPUT now starts at 7.5, so the reverbs come out at about the level they went in. At unity (5.5) the factory programs came out 7-17 dB quieter, which could sound like nothing getting through. Saved sessions keep their setting.',
          'On Windows it no longer goes silent for good after about 3.6 hours running.',
          "A bad (NaN or infinite) input no longer leaves it silent until it's reloaded.",
          "The latency it reports is right when the DAW changes the sample rate while it's still starting up.",
          "The display's dots are sharp at every size. At 100 % and 125 % and in resized windows they used to blur into uneven greys.",
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'al-fx-quad2',
    emulates: 'Alesis QuadraVerb 2',
    year: 1994,
    type: 'multi-effects',
    status: 'working',
    withoutRom: 'none',
    standalone: false,
    keywords: 'quadraverb 2 quadraverb2 qv2 q2 alesis reverb delay chorus flange pitch shifter leslie eq overdrive multi effects adat',
    nav: true,
    release: { version: '0.1.4', tag: 'al-fx-quad2-v0.1.4', stage: 'beta', mac: 'al-fx-quad2-0.1.4-mac.pkg', windows: 'al-fx-quad2-0.1.4-windows.zip', linux: 'al-fx-quad2-0.1.4-linux.tar.gz' },
    changes: [
      {
        version: '0.1.4',
        notes: [
          "There's a SYNC button on the bar, and it's on in a new instance. It sends your DAW's tempo to the QuadraVerb 2, so the TAP TEMPO delays follow it. Projects you saved before this version open with SYNC off, so they sound the same.",
          'The unit ignores small changes of tempo, so from 120 BPM you have to go to 122 before the delay moves.',
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'It no longer uses a burst of CPU each time the sound stops, which could crackle with a small buffer.',
          'MIDI OUT no longer sends your DAW wrong notes when a clock lands in the middle of one.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
          "Windows: saving a project while the DAW's audio was off could freeze the DAW for several seconds, and that's fixed too.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "The display's dots come out the same size at every window size and screen scale. Before, some were one pixel wide and others two, so the text was harder to read.",
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'lx-fx-v',
    emulates: 'Lexicon Vortex',
    year: 1994,
    type: 'multi-effects',
    status: 'working',
    withoutRom: 'none',
    standalone: false,
    keywords: 'vortex lexicon audio morphing processor morph a/b delay echo tap tempo chorus flanger rotary resonator looper envelope pedal multi effects',
    nav: true,
    release: { version: '0.1.3', tag: 'lx-fx-v-v0.1.3', stage: 'beta', mac: 'lx-fx-v-0.1.3-mac.pkg', windows: 'lx-fx-v-0.1.3-windows.zip', linux: 'lx-fx-v-0.1.3-linux.tar.gz' },
    changes: [
      {
        version: '0.1.3',
        notes: [
          'It no longer uses a burst of CPU each time the sound stops, which could crackle with a small buffer.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
          "Windows: saving a project while the DAW's audio was off could freeze the DAW for several seconds, and that's fixed too.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'The rear leaves the Vortex and Lexicon names for your own artwork, as it does the logo.',
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'bb-exciter-362',
    emulates: 'BBE 362 Sonic Maximizer',
    year: 1993,
    type: 'exciter',
    status: 'working',
    withoutRom: 'not-needed',
    standalone: false,
    keywords: 'bbe 362 sonic maximizer exciter enhancer xr-1071 lo contour process rack effect',
    nav: true,
    release: { version: '0.1.3', tag: 'bb-exciter-362-v0.1.3', stage: 'beta', mac: 'bb-exciter-362-0.1.3-mac.pkg', windows: 'bb-exciter-362-0.1.3-windows.zip', linux: 'bb-exciter-362-0.1.3-linux.tar.gz' },
    changes: [
      {
        version: '0.1.3',
        notes: [
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'te-comp-2a',
    emulates: 'Teletronix LA-2A',
    year: 1966,
    type: 'leveling amplifier',
    status: 'working',
    withoutRom: 'not-needed',
    standalone: false,
    keywords: 'teletronix la-2a la2a ua urei compressor limiter optical opto leveling levelling amplifier tube valve t4 dynamics rack effect',
    nav: true,
    release: { version: '0.1.2', tag: 'te-comp-2a-v0.1.2', stage: 'beta', mac: 'te-comp-2a-0.1.2-mac.pkg', windows: 'te-comp-2a-0.1.2-windows.zip', linux: 'te-comp-2a-0.1.2-linux.tar.gz' },
    changes: [
      {
        version: '0.1.2',
        notes: [
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'al-comp-3630',
    emulates: 'Alesis 3630',
    year: 1991,
    type: 'compressor/limiter with gate',
    status: 'working',
    withoutRom: 'not-needed',
    standalone: false,
    keywords: 'alesis 3630 compressor limiter gate expander rms peak side chain sidechain dynamics rack effect',
    nav: true,
    release: { version: '0.1.3', tag: 'al-comp-3630-v0.1.3', stage: 'beta', mac: 'al-comp-3630-0.1.3-mac.pkg', windows: 'al-comp-3630-0.1.3-windows.zip', linux: 'al-comp-3630-0.1.3-linux.tar.gz' },
    changes: [
      {
        version: '0.1.3',
        notes: [
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'The front leaves 3630 COMPRESSOR for your own artwork, as it does the logo.',
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ev-fx-3000',
    emulates: 'Eventide H3000',
    year: 1989,
    type: 'multi-effects',
    status: 'working',
    withoutRom: 'none',
    standalone: false,
    keywords: 'eventide h3000 h3000se h3000-se se ultra harmonizer ultra-harmonizer pitch shifter shift diatonic micropitch micro pitch reverse reverb delay flanger chorus multi effects rack',
    nav: true,
    release: { version: '0.1.3', tag: 'ev-fx-3000-v0.1.3', stage: 'beta', mac: 'ev-fx-3000-0.1.3-mac.pkg', windows: 'ev-fx-3000-0.1.3-windows.zip', linux: 'ev-fx-3000-0.1.3-linux.tar.gz' },
    changes: [
      {
        version: '0.1.3',
        notes: [
          "There's a SYNC button on the bar, and it's on in a new instance. It sends your DAW's tempo to the H3000, so the programs made for MIDI clock follow it, like 694 MIDI 3 ON 2 and 696 MIDIPLEX. Projects you saved before this version open with SYNC off, so they sound the same.",
          'After a change of tempo the echoes take about 7 seconds to settle, because the unit moves them slowly.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'It no longer uses a burst of CPU each time the sound stops, which could crackle with a small buffer.',
          'MIDI OUT no longer sends your DAW wrong notes when a clock lands in the middle of one.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
          "Windows: saving a project while the DAW's audio was off could freeze the DAW for several seconds, and that's fixed too.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          "The panel looks closer to a real H3000. The display's lit dots are brighter, and we redrew the knob, the keys and the lettering from photos.",
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'em-drums-d',
    emulates: 'E-mu Drumulator',
    year: 1983,
    type: 'drum machine',
    status: 'working',
    withoutRom: 'voice',
    keywords: 'drumulator emu e-mu drum machine drums sampled 8-bit z80 ssm2044 1983',
    nav: true,
    release: { version: '0.1.7', tag: 'em-drums-d-v0.1.7', stage: 'beta', mac: 'em-drums-d-0.1.7-mac.pkg', windows: 'em-drums-d-0.1.7-windows.zip', linux: 'em-drums-d-0.1.7-linux.tar.gz' },
    changes: [
      {
        version: '0.1.7',
        notes: [
          "With SYNC on HOST, the Drumulator stays on your DAW's 16ths when you loop or start partway through a song. It used to come in off the beat.",
          'The single outs play in DAWs that open them in stereo. They could play very loud noise there instead of the drums.',
          'A project saved at 176.4 or 192 kHz no longer plays slowly when you open it at a lower rate.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.6',
        notes: [
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off.",
        ],
      },
      {
        version: '0.1.5',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "About 9 dB louder, in line with our newer drum machines: the kit's loudest sound peaks at about -6 dBFS.",
          'Projects saved with an earlier version keep their old level.',
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'An open window uses less CPU, because the panel only redraws what changed.',
          'When ROMs are missing, the list of what it needs scrolls, so you can see all of them.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'Bitwig: the sequencer no longer stops when its track is soloed but not selected.',
          'With SYNC on, a start that reaches the Drumulator a little past a 16th, as it can in Logic with plug-in latency compensation on, plays from that 16th and catches up at once. Before, it ran one sync clock late (21 ms at 120 BPM).',
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Now on Linux, as a VST3, an LV2 and a standalone app.',
          "The ROMs window lists the factory tape (Drumulator Save3.wav) as optional, and says what you're missing without it: the memory starts cleared.",
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ko-digital-1',
    emulates: 'Korg M1',
    year: 1988,
    type: 'workstation',
    status: 'working',
    withoutRom: 'none',
    keywords: 'm1 korg workstation digital rompler pcm ai synthesis v50 mde universe piano organ 2 house 1988',
    nav: true,
    release: { version: '0.1.6', tag: 'ko-digital-1-v0.1.6', stage: 'beta', mac: 'ko-digital-1-0.1.6-mac.pkg', windows: 'ko-digital-1-0.1.6-windows.zip', linux: 'ko-digital-1-0.1.6-linux.tar.gz' },
    changes: [
      {
        version: '0.1.6',
        notes: [
          "There's a SYNC button on the bar. Turn it on and the M1 plays its song along with your DAW, from the same place and at the same tempo. It's off in a new instance, and while it's on it adds 55 ms of latency.",
        ],
      },
      {
        version: '0.1.5',
        notes: [
          "The M1's sequencer keeps playing in DAWs that put a plugin to sleep when no notes come in. We told them it goes quiet after 12 seconds, which isn't true while a song plays.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "An All Data dump from the M1 reaches your DAW in one piece. It used to arrive broken up, so you couldn't send it back.",
          'Some drum samples, like G#3 in Drums #1, no longer end in a long loud hiss. They stop at their end now, as on a real M1.',
          'The START/STOP lamp flashes on every beat. It used to miss some.',
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "The display's dots come out the same size at every window size and screen scale. Before, some were one pixel wide and others two, so the text was harder to read.",
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "The filter works the way the tables in Korg's own filter chips say. Two hi-hats and a clap were about 2 dB off recordings of a real M1, and now they're within 0.5 dB, up to 12 kHz.",
          'The left and right sides of the effects have the same timing as on a real M1. Reverbs were too bright before.',
          'Drum programs: each key stops where its sample ends. Some keys played other drums after their own.',
          "With Korg's factory reload in the ROM folder, a new instance has its combinations, songs and drum kits too, not just the programs.",
          'REAR: each output has a cable now, with a tag that names the output it reaches in your DAW.',
          'Projects saved with an earlier version keep their sound, apart from the drum fix.',
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'POWER boots the firmware in real time, so it takes about 2 seconds to come back on. It used to come straight back on.',
          'A white PNG as your own artwork comes out white. It used to come out dark grey.',
          'The panel follows a control the DAW automates.',
          'When ROMs are missing, the list of what it needs scrolls, so you can see all of them.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'al-drums-16',
    emulates: 'Alesis HR-16',
    year: 1987,
    type: 'drum machine',
    status: 'working',
    withoutRom: 'none',
    keywords: 'hr16 hr-16 alesis drum machine drums sampled 16-bit 80c31 dm3ag 1987',
    nav: true,
    release: { version: '0.1.6', tag: 'al-drums-16-v0.1.6', stage: 'beta', mac: 'al-drums-16-0.1.6-mac.pkg', windows: 'al-drums-16-0.1.6-windows.zip', linux: 'al-drums-16-0.1.6-linux.tar.gz' },
    changes: [
      {
        version: '0.1.6',
        notes: [
          'With SYNC on HOST, a loop in your DAW no longer goes silent after the first time round.',
          "With SYNC on HOST, a pattern always starts from step 1 on your DAW's next bar, so if you press Play in the middle of a bar you'll hear nothing until the next one. Songs still start wherever you press Play.",
          'MIDI OUT no longer sends your DAW wrong notes when a clock lands in the middle of one.',
          'A project saved at 176.4 or 192 kHz no longer plays slowly when you open it at a lower rate.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.5',
        notes: [
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off. The HR-16 still follows a clock from your MIDI input.",
          "A memory dump from the HR-16 reaches your DAW whole now. Anything over 4 KB used to get lost, so a unit with a lot in its memory couldn't send it.",
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "The display's dots come out the same size at every window size and screen scale. Before, some were one pixel wide and others two, so the text was harder to read.",
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "About 16 dB louder, in line with our newer drum machines: the default kit's loudest sound peaks at about -6 dBFS.",
          'Projects saved with an earlier version keep their old level.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'An open window uses less CPU, because the panel only redraws what changed.',
          'When ROMs are missing, the list of what it needs scrolls, so you can see all of them.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Bitwig: the sequencer no longer stops when its track is soloed but not selected.',
        ],
      },
      {
        version: '0.1.0',
        notes: ['The first release, a beta.'],
      },
    ],
  },
  {
    slug: 'al-drums-16b',
    emulates: 'Alesis HR-16:B',
    year: 1989,
    type: 'drum machine',
    status: 'working',
    withoutRom: 'none',
    keywords: 'hr16b hr-16b hr-16:b alesis drum machine drums sampled 16-bit 80c31 dm3ag 1989',
    nav: true,
    release: { version: '0.1.6', tag: 'al-drums-16b-v0.1.6', stage: 'beta', mac: 'al-drums-16b-0.1.6-mac.pkg', windows: 'al-drums-16b-0.1.6-windows.zip', linux: 'al-drums-16b-0.1.6-linux.tar.gz' },
    changes: [
      {
        version: '0.1.6',
        notes: [
          'With SYNC on HOST, a loop in your DAW no longer goes silent after the first time round.',
          "With SYNC on HOST, a pattern always starts from step 1 on your DAW's next bar, so if you press Play in the middle of a bar you'll hear nothing until the next one. Songs still start wherever you press Play.",
          'MIDI OUT no longer sends your DAW wrong notes when a clock lands in the middle of one.',
          'A project saved at 176.4 or 192 kHz no longer plays slowly when you open it at a lower rate.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.5',
        notes: [
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off. The HR-16:B still follows a clock from your MIDI input.",
          "A memory dump from the HR-16:B reaches your DAW whole now. Anything over 4 KB used to get lost, so a unit with a lot in its memory couldn't send it.",
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "The display's dots come out the same size at every window size and screen scale. Before, some were one pixel wide and others two, so the text was harder to read.",
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "About 16 dB louder, in line with our newer drum machines: the default kit's loudest sound peaks at about -6 dBFS.",
          'Projects saved with an earlier version keep their old level.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'An open window uses less CPU, because the panel only redraws what changed.',
          'When ROMs are missing, the list of what it needs scrolls, so you can see all of them.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Bitwig: the sequencer no longer stops when its track is soloed but not selected.',
        ],
      },
      {
        version: '0.1.0',
        notes: ['The first release, a beta.'],
      },
    ],
  },
  {
    slug: 'ro-drums-606',
    emulates: 'Roland TR-606 Drumatix',
    year: 1981,
    type: 'drum machine',
    status: 'working',
    withoutRom: 'voice',
    keywords: 'tr606 tr-606 606 drumatix roland drum machine drums analog sequencer upd650c 1981',
    nav: true,
    release: { version: '0.1.5', tag: 'ro-drums-606-v0.1.5', stage: 'beta', mac: 'ro-drums-606-0.1.5-mac.pkg', windows: 'ro-drums-606-0.1.5-windows.zip', linux: 'ro-drums-606-0.1.5-linux.tar.gz' },
    changes: [
      {
        version: '0.1.5',
        notes: [
          'With SYNC on HOST, the pattern keeps its place when the tempo changes inside a loop.',
          'About 1 Play in 300 used to run 21 ms early until you pressed Stop, and that no longer happens.',
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'An open window uses less CPU, because the panel only redraws what changed.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.1',
        notes: [
          "With Sync to Host on, every start is on the DAW's grid. About every other start used to run the whole pattern one sync clock late (25 ms at 100 BPM).",
          'A start that reaches the 606 a little past a 16th, as it can in Logic with plug-in latency compensation on, plays from that 16th and catches up at once.',
        ],
      },
      {
        version: '0.1.0',
        notes: ['The first release, a beta.'],
      },
    ],
  },
  {
    slug: 'mo-mono-mmd',
    emulates: 'Moog Minimoog Model D',
    year: 1970,
    type: 'mono synth',
    status: 'working',
    withoutRom: 'not-needed',
    keywords: 'minimoog mini moog model d moog ladder filter analogue analog mono monophonic bass lead glide feedback overdrive external input',
    nav: true,
    release: { version: '0.1.4', tag: 'mo-mono-mmd-v0.1.4', stage: 'beta', mac: 'mo-mono-mmd-0.1.4-mac.pkg', windows: 'mo-mono-mmd-0.1.4-windows.zip', linux: 'mo-mono-mmd-0.1.4-linux.tar.gz' },
    changes: [
      {
        version: '0.1.4',
        notes: [
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
          'Windows: the Minimoog no longer goes silent after it has played for about 12 hours.',
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'You can play your own audio into the Minimoog in the standalone app. EXT IN on the bar steps through OFF, PHONES (the feedback cable) and ON (your audio input), and Options picks the input.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.0',
        notes: ['The first release, a beta.'],
      },
    ],
  },
  {
    slug: 'se-mono-p1',
    emulates: 'Sequential Circuits Pro-One',
    year: 1981,
    type: 'mono synth',
    status: 'working',
    withoutRom: 'not-needed',
    keywords: 'pro-one pro one sequential circuits sci prophet curtis cem3340 cem3320 analogue analog mono monophonic bass lead arpeggiator sequencer',
    nav: true,
    release: { version: '0.1.5', tag: 'se-mono-p1-v0.1.5', stage: 'beta', mac: 'se-mono-p1-0.1.5-mac.pkg', windows: 'se-mono-p1-0.1.5-windows.zip', linux: 'se-mono-p1-0.1.5-linux.tar.gz' },
    changes: [
      {
        version: '0.1.5',
        notes: [
          "There's a SYNC button on the bar. Turn it on and your DAW clocks the sequencer and the arpeggiator, a step per 1/16 or another step you pick. It's off in a new instance.",
          'If you play SEQ 1 and then record into SEQ 2, the notes go into SEQ 2. They used to go into SEQ 1.',
          'A project you save while recording a sequence keeps that sequence, and the recording is over when you open it. It used to open with that sequence empty.',
          'When you let go of an arpeggio and play a new chord right after, the new one starts from its first note. It used to carry on from where the last one was.',
        ],
      },
      {
        version: '0.1.4',
        notes: [
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'You can play your own audio into the Pro-One in the standalone app. Click AUDIO IN on the bar, and pick the input in Options.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      {
        version: '0.1.0',
        notes: ['The first release, a beta.'],
      },
    ],
  },
  {
    slug: 'em-digital-p1',
    emulates: 'E-mu Proteus/1 XR',
    year: 1989,
    type: 'sound module',
    status: 'working',
    withoutRom: 'none',
    keywords: 'proteus proteus/1 proteus 1 xr emu e-mu rompler sample pcm multi-timbral 68000 rack 1u stereo piano pop rock 1989',
    nav: true,
    release: { version: '0.1.5', tag: 'em-digital-p1-v0.1.5', stage: 'beta', mac: 'em-digital-p1-0.1.5-mac.pkg', windows: 'em-digital-p1-0.1.5-windows.zip', linux: 'em-digital-p1-0.1.5-linux.tar.gz' },
    changes: [
      {
        version: '0.1.5',
        notes: [
          "Presets 384 to 511 play with the ProtoLogic expansion's eight wave ROMs, which you can now add to your ROM folder. Without them, 80 of the 128 make no sound.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.4',
        notes: ['A bank of presets sent from your DAW in one go loads whole. Past 64 KB, the last presets used to be lost.'],
      },
      {
        version: '0.1.3',
        notes: [
          "The display's dots come out the same size at every window size and screen scale. Before, some were one pixel wide and others two, so the text was harder to read.",
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'The MIDI LED blinks when MIDI comes in. Its flashes were too short for the panel to catch.',
          'When ROMs are missing, the list of what it needs scrolls, so you can see all of them.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      { version: '0.1.1', notes: ['The About box thanks EPREP for their Proteus research.'] },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ob-poly-1000',
    emulates: 'Oberheim Matrix-1000',
    year: 1988,
    type: 'poly synth module',
    status: 'working',
    withoutRom: 'none',
    keywords: 'matrix-1000 matrix 1000 oberheim matrix-6 matrix 6 poly polyphonic analog six voice module rack 1u cem3396 dco 1000 patches 6809 1988',
    nav: true,
    release: { version: '0.1.4', tag: 'ob-poly-1000-v0.1.4', stage: 'beta', mac: 'ob-poly-1000-0.1.4-mac.pkg', windows: 'ob-poly-1000-0.1.4-windows.zip', linux: 'ob-poly-1000-0.1.4-linux.tar.gz' },
    changes: [
      {
        version: '0.1.4',
        notes: [
          'A project saved in the first few seconds of its very first start no longer opens silent.',
          'Pressing POWER during that first start no longer leaves it silent.',
          "The display's digits fit inside their window.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'It answers the Device Inquiry that editors like Matrix-Control start with. It used to ignore it, so they timed out.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      { version: '0.1.1', notes: ['It uses about 40 % less CPU, so chords crackle far less on older computers.', 'The voices run at twice the sample rate now, not four times, and sound the same.'] },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'em-drums-12',
    emulates: 'E-mu SP-12 Turbo',
    year: 1985,
    type: 'sampling drum machine',
    status: 'working',
    withoutRom: 'voice',
    keywords: 'sp-12 sp12 sp 12 turbo emu e-mu drum machine drums sampler sampling sampled 12-bit z80 ssm2044 hip hop boom bap 1985',
    nav: true,
    release: { version: '0.1.4', tag: 'em-drums-12-v0.1.4', stage: 'beta', mac: 'em-drums-12-0.1.4-mac.pkg', windows: 'em-drums-12-0.1.4-windows.zip', linux: 'em-drums-12-0.1.4-linux.tar.gz' },
    changes: [
      {
        version: '0.1.4',
        notes: [
          "The metronome clicks all the way through a pattern now, as on the real one. It used to go quiet whenever no drum was playing. Turn METRONOME VOLUME down if you don't want it.",
          "Kicks and other low sounds no longer distort when you sample them. Sounds you sampled with an earlier version stay distorted, so you'll need to sample those again.",
          'With SYNC on HOST, the SP-12 plays in a loop that has no bar line in it. It used to stay silent.',
          'The single outs play in DAWs that open them in stereo. They used to stay silent there.',
          'MIDI OUT no longer sends your DAW wrong notes when a clock lands in the middle of one.',
          'MIDI notes play a little sooner in fast runs, because we were reading MIDI IN about 10 % slower than a real cable sends it.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
          "Windows: saving a project while the DAW's audio was off could freeze the DAW for several seconds, and that's fixed too.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'You can sample in the standalone app now. Click SAMPLE INPUT under the panel, and pick the input in Options.',
          "The standalone app has no SYNC any more, because there's no DAW for it to follow, and turning it on stopped the sequencer.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "The display's dots come out the same size at every window size and screen scale. Before, some were one pixel wide and others two, so the text was harder to read.",
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          'When ROMs are missing, the list of what it needs scrolls, so you can see all of them.',
          "The panel works while the DAW is stopped. Some DAWs don't run a plugin until you press Play, so the keys and the display did nothing until then.",
          'Mac: Ableton Live lists the VST3 now. Our installer broke its signature, and Live leaves out a plugin like that without saying so.',
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ro-drums-707',
    emulates: 'Roland TR-707 Rhythm Composer',
    year: 1985,
    type: 'drum machine',
    status: 'working',
    withoutRom: 'voice',
    keywords: 'tr707 tr-707 707 rhythm composer roland drum machine drums sampled sequencer hd6303 house chicago 1985',
    nav: true,
    release: { version: '0.1.4', tag: 'ro-drums-707-v0.1.4', stage: 'beta', mac: 'ro-drums-707-0.1.4-mac.pkg', windows: 'ro-drums-707-0.1.4-windows.zip', linux: 'ro-drums-707-0.1.4-linux.tar.gz' },
    changes: [
      {
        version: '0.1.4',
        notes: [
          'The single outs play in DAWs that open them in stereo. A user found them silent in Bitwig.',
          'With SYNC on HOST, the 707 plays in a loop that has no bar line in it. It used to stay silent.',
          'X2 RESONATOR in SERVICE no longer clicks as you turn it.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          'MIDI notes play a little sooner, because we were reading MIDI IN about 10 % slower than a real cable sends it.',
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "The ride and crash were far too quiet against the rest of the kit, by about 13 dB. We'd modelled the cymbal circuit of later 707s, but every recording we've compared matches the early one, so that's what you get now.",
          "We fitted the cymbals' decays and accent levels again to go with it, so the ride's decay is closer to real units.",
        ],
      },
      {
        version: '0.1.1',
        notes: [
          "State's Save and Load remember their folder for each plugin. Before, every Lemus plugin shared one, so a Save could open the folder you'd last used in another plugin.",
        ],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ya-drums-30',
    emulates: 'Yamaha RY30',
    year: 1991,
    type: 'drum machine',
    status: 'working',
    withoutRom: 'none',
    keywords: 'ry30 ry-30 ry 30 yamaha rhythm programmer drum machine drums sampled awm2 pads sequencer hd6303 1991',
    nav: true,
    release: { version: '0.1.3', tag: 'ya-drums-30-v0.1.3', stage: 'beta', mac: 'ya-drums-30-0.1.3-mac.pkg', windows: 'ya-drums-30-0.1.3-windows.zip', linux: 'ya-drums-30-0.1.3-linux.tar.gz' },
    changes: [
      {
        version: '0.1.3',
        notes: [
          "With SYNC on HOST, a pattern always starts from step 1 on your DAW's next bar, so if you press Play in the middle of a bar you'll hear nothing until the next one. It used to come in off the beat after a Stop.",
          "SYNC: HOST sets the RY30's own SYNC CLOCK to MIDI for you.",
          'Starting past bar 1024 no longer stops the RY30 with "MIDI Buffer Full".',
          'Demo song 2 fades out at the end, as on a real RY30. Its last crash used to go on and on.',
          'The single outs play in DAWs that open them in stereo. They used to stay silent there.',
          'MIDI OUT no longer sends your DAW wrong notes while a song plays.',
          'The panel around the wheel has the right shape.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.2',
        notes: [
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off. The RY30 still follows a clock from your MIDI input, with its SYNC CLOCK on MIDI.",
          'A memory dump from the RY30 reaches your DAW whole now. It used to get lost.',
        ],
      },
      { version: '0.1.1', notes: ['A long SysEx sent from your DAW goes in whole. Anything over 8 KB used to get cut off.'] },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
  {
    slug: 'ka-drums-100',
    emulates: 'Kawai R-100',
    year: 1987,
    type: 'drum machine',
    status: 'working',
    withoutRom: 'none',
    keywords: 'r100 r-100 r 100 kawai digital drum machine drums sampled 12-bit pads sequencer m50734 m60009 electronic jazz fusion kit 1987',
    nav: true,
    release: { version: '0.1.4', tag: 'ka-drums-100-v0.1.4', stage: 'beta', mac: 'ka-drums-100-0.1.4-mac.pkg', windows: 'ka-drums-100-0.1.4-windows.zip', linux: 'ka-drums-100-0.1.4-linux.tar.gz' },
    changes: [
      {
        version: '0.1.4',
        notes: [
          "SYNC: HOST sets the R-100's own SYNC to EXT for you, so it follows your DAW's tempo. It used to start with the DAW and then play at its own tempo.",
          'With SYNC on HOST, a loop in your DAW no longer goes silent after the first time round.',
          "With SYNC on HOST, a pattern always starts from step 1 on your DAW's next bar, so if you press Play in the middle of a bar you'll hear nothing until the next one. It used to come in late after a Stop.",
          'MIDI OUT no longer sends your DAW wrong notes when a clock lands in the middle of one.',
          'A project saved at 176.4 or 192 kHz no longer plays slowly when you open it at a lower rate.',
          "The panel doesn't redraw at every mouse move any more, which used up CPU.",
          "Windows: the plugin could crash as it loaded in a DAW that brings an old copy of a Microsoft library (MSVCP140.dll). It has its own copy now, so that can't happen.",
          "Windows: removing the plugin could crash the DAW, so it now stays loaded until you close the DAW. That means you'll need to close your DAW before you install an update.",
        ],
      },
      {
        version: '0.1.3',
        notes: [
          "The standalone app has no SYNC any more, because there's no DAW for it to follow. A session saved with SYNC on opens there with it off. The R-100 still follows a clock from your MIDI input.",
          'A memory dump from the R-100 reaches your DAW whole now. It used to get lost.',
        ],
      },
      {
        version: '0.1.2',
        notes: [
          'A memory dump sent from your DAW loads whole now. Anything over about 1 KB used to get cut off, and the R-100 showed ERROR.',
          "With Kawai's factory settings (R100.syx) in the ROM folder, a new instance starts with Kawai's demo patterns, songs and chain, as a unit did when it left the factory.",
        ],
      },
      {
        version: '0.1.1',
        notes: ["On Windows, deleting its track or closing the project could freeze the DAW, or freeze it and then crash it. It doesn't now."],
      },
      { version: '0.1.0', notes: ['The first release, a beta.'] },
    ],
  },
];

// True if version a is newer than b, number by number (0.10.0 is newer than 0.9.1).
export const isNewer = (a: string, b: string) => {
  const x = a.split('.').map(Number), y = b.split('.').map(Number);
  for (let i = 0; i < Math.max(x.length, y.length); i++)
    if ((x[i] || 0) !== (y[i] || 0)) return (x[i] || 0) > (y[i] || 0);
  return false;
};

export const bySlug = (slug: string) => machines.find((m) => m.slug === slug)!;

// The source of a release, next to its downloads: the binaries are AGPLv3, and the licence
// accepts the source offered from the same place. Each release is tagged there (Release.tag).
export const sourceOf = (r: Release) => `https://github.com/lemus-dev/lemus/tree/${r.tag}`;

// The installers are attached to the release on GitHub (its tag), which counts their downloads.
// public/_redirects sends the old /download/<file> links there.
export const assetOf = (r: Release, file: string) =>
  `https://github.com/lemus-dev/lemus/releases/download/${r.tag}/${file}`;

export const downloadLinks = (m: Machine): { mac: string; windows: string; linux?: string } =>
  m.release
    ? {
        mac: assetOf(m.release, m.release.mac),
        windows: assetOf(m.release, m.release.windows),
        linux: m.release.linux && assetOf(m.release, m.release.linux),
      }
    : { mac: '/download', windows: '/download' };

// Each system the plugins run on, and the formats for it. Linux: Ubuntu 22.04, Debian 12, Fedora 36 or
// newer (built on Ubuntu 22.04, glibc 2.35), for releases with a Linux file (platformsOf).
export const platforms: [string, string][] = [
  ['macOS 11+', 'Universal: AU, VST3, standalone'],
  ['Windows 10+', 'VST3, standalone'],
  ['Linux', 'x64: VST3, LV2, standalone'],
];

// The systems a release is for: Linux only once it has a Linux file.
export const platformsOf = (r: Release | null) => platforms.filter(([os]) => os !== 'Linux' || !!r?.linux);
