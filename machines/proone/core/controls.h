// The Pro-One's panel as the circuit sees it: every knob's rotation on the panel's own 0-10
// scale, every switch's position, the two wheels. docs/circuit/README.md says what each one is
// wired to.
#pragma once

namespace proone {

// A ROUTE switch: which modulation bus a source goes on.
enum class Route { Wheel, Direct };
// A destination switch: WH (the wheel bus), OFF, DIR (the direct bus).
enum class Dest { Wheel, Off, Direct };
// SEQUENCER bank selector and ARPEGGIATOR direction, both three-position.
enum class SeqBank { Seq1, Off, Seq2 };
enum class Arp { Up, Off, UpDown };

struct Controls {
	// OSCILLATOR A
	double oscAFreq = 0, oscAPw = 5; // FREQUENCY 0: in tune (TM100A 5-2)
	int oscAOctave = 1; // the rotary OCTAVE switch, 0-3
	bool oscASaw = true, oscAPulse = false, oscASync = false;
	// OSCILLATOR B
	double oscBFreq = 0, oscBPw = 5;
	int oscBOctave = 1;
	bool oscBSaw = false, oscBTri = false, oscBPulse = false;
	bool oscBLoFreq = false, oscBKybd = true;
	// GLIDE
	double glide = 0;
	bool glideAuto = false;
	// MIXER
	double mixA = 7, mixB = 0, mixNoise = 0;
	// FILTER and its envelope
	double cutoff = 6, resonance = 0, filtEnvAmt = 3, filtKbdAmt = 5;
	double filtA = 0, filtD = 4, filtS = 3, filtR = 3;
	// AMPLIFIER envelope
	double ampA = 0, ampD = 4, ampS = 8, ampR = 3;
	// MODULATION
	double lfoFreq = 5;
	bool lfoSaw = false, lfoTri = true, lfoSquare = false;
	double modFiltEnvAmt = 0, modOscBAmt = 0, modLfoAmt = 0;
	Route routeFiltEnv = Route::Direct, routeOscB = Route::Direct, routeLfo = Route::Wheel;
	Dest destOscAFreq = Dest::Off, destOscAPw = Dest::Off, destOscBFreq = Dest::Off, destOscBPw = Dest::Off, destFilter = Dest::Off;
	// MODE
	bool retrig = false, repeat = false, drone = false;
	// SEQUENCER and ARPEGGIATOR
	SeqBank seq = SeqBank::Off;
	bool record = false;
	Arp arp = Arp::Off;
	// MASTER
	double volume = 7, masterTune = 5;
};

// The wheels: PITCH -1 (down) to 1 (up), centred at 0 by its spring; MOD 0 to 1.
struct Wheels {
	double pitch = 0, mod = 0;
};

// The rear panel's inputs, as plugged in. (AUDIO IN is the plugin's side-chain, GATE/CLK IN its SYNC.)
struct Jacks {
	bool extAudio = false; // something in AUDIO IN: its tip switch lifts the noise source
	bool clkIn = false;    // something in GATE/CLK IN: its contact lifts the LFO's square off the clock
};

} // namespace proone
