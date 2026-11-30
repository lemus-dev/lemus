// kchost: one live instance of KORG's M1 (KORG Collection, an Audio Unit) as a black-box
// reference. Its own window stays open, so whatever is set there (Program mode, say) holds, and
// jobs dropped into a folder are rendered offline from that same instance. KORG's demo restores
// no saved state, so a fresh instance per render (lemus-render) is always in its defaults.
//
//   kchost JOBDIR        (build.sh builds it)
//
// A job is JOBDIR/NAME.json; kchost writes NAME.wav (48 kHz, stereo float, outputs 1/2) and
// renames the job NAME.done:
//   {"seconds": 4.0,                         length rendered
//    "params": {"TRACK1 IFX SWITCH": 0.0},   by the plugin's own names, raw values, set first
//    "events": [[0.0, 192, 13], [0.5, 144, 60, 100], [2.0, 128, 60, 0]]}   [time s, MIDI bytes]
// It prints the plugin's parameters (name, raw range, value) at start. Never quit it mid-job.
#import <AppKit/AppKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AUCocoaUIView.h>
#import <CoreAudioKit/CoreAudioKit.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

static AudioUnit g_au = nullptr;
static double g_rate = 48000.0;
static double g_sampleTime = 0;
static std::map<std::string, AudioUnitParameterID> g_params;

static void listParams()
{
	UInt32 size = 0;
	if (AudioUnitGetPropertyInfo(g_au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, &size, nullptr) != noErr)
		return;
	std::vector<AudioUnitParameterID> ids(size / sizeof(AudioUnitParameterID));
	AudioUnitGetProperty(g_au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids.data(), &size);
	for (auto id : ids)
	{
		AudioUnitParameterInfo info{};
		UInt32 is = sizeof(info);
		if (AudioUnitGetProperty(g_au, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global, id, &info, &is) != noErr)
			continue;
		char name[128] = "";
		if (info.cfNameString)
			CFStringGetCString(info.cfNameString, name, sizeof(name), kCFStringEncodingUTF8);
		else
			std::snprintf(name, sizeof(name), "%s", info.name);
		AudioUnitParameterValue v = 0;
		AudioUnitGetParameter(g_au, id, kAudioUnitScope_Global, 0, &v);
		g_params[name] = id;
		std::printf("param %5u  %-28s %8.3f .. %8.3f  = %.3f\n", unsigned(id), name, info.minValue, info.maxValue, v);
	}
	std::fflush(stdout);
}

static bool writeWav(const std::string &path, const std::vector<float> &l, const std::vector<float> &r)
{
	FILE *f = std::fopen(path.c_str(), "wb");
	if (!f)
		return false;
	const uint32_t n = uint32_t(l.size()), rate = uint32_t(g_rate), bytes = n * 8;
	auto u32 = [&](uint32_t x) { std::fwrite(&x, 4, 1, f); };
	auto u16 = [&](uint16_t x) { std::fwrite(&x, 2, 1, f); };
	std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); u32(16);
	u16(3); u16(2); u32(rate); u32(rate * 8); u16(8); u16(32);
	std::fwrite("data", 1, 4, f); u32(bytes);
	for (uint32_t i = 0; i < n; ++i)
	{
		std::fwrite(&l[i], 4, 1, f);
		std::fwrite(&r[i], 4, 1, f);
	}
	std::fclose(f);
	return true;
}

static void runJob(NSString *jobPath)
{
	NSData *data = [NSData dataWithContentsOfFile:jobPath];
	NSDictionary *job = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
	NSString *base = [jobPath stringByDeletingPathExtension];
	if (![job isKindOfClass:[NSDictionary class]])
	{
		[[NSFileManager defaultManager] moveItemAtPath:jobPath toPath:[base stringByAppendingPathExtension:@"bad"] error:nil];
		return;
	}
	NSDictionary *params = job[@"params"];
	for (NSString *name in params)
	{
		auto it = g_params.find(name.UTF8String);
		if (it == g_params.end())
			std::printf("%s: no parameter \"%s\"\n", base.lastPathComponent.UTF8String, name.UTF8String);
		else
			AudioUnitSetParameter(g_au, it->second, kAudioUnitScope_Global, 0, [params[name] floatValue], 0);
	}
	struct Ev { int64_t at; UInt32 b0, b1, b2; };
	std::vector<Ev> evs;
	for (NSArray *e in job[@"events"])
		if (e.count >= 2)
			evs.push_back({int64_t([e[0] doubleValue] * g_rate), UInt32([e[1] intValue]), e.count > 2 ? UInt32([e[2] intValue]) : 0,
			               e.count > 3 ? UInt32([e[3] intValue]) : 0});
	std::stable_sort(evs.begin(), evs.end(), [](const Ev &a, const Ev &b) { return a.at < b.at; });
	const int64_t total = int64_t([job[@"seconds"] doubleValue] * g_rate);
	constexpr UInt32 kSlice = 256;
	std::vector<float> outL, outR, bl(kSlice), br(kSlice);
	outL.reserve(size_t(total));
	outR.reserve(size_t(total));
	size_t next = 0;
	for (int64_t pos = 0; pos < total; pos += kSlice)
	{
		const UInt32 frames = UInt32(std::min<int64_t>(kSlice, total - pos));
		while (next < evs.size() && evs[next].at < pos + frames)
		{
			const auto &e = evs[next++];
			MusicDeviceMIDIEvent(g_au, e.b0, e.b1, e.b2, UInt32(std::max<int64_t>(0, e.at - pos)));
		}
		struct { AudioBufferList list; AudioBuffer second; } abl{};
		abl.list.mNumberBuffers = 2;
		abl.list.mBuffers[0] = { 1, frames * 4, bl.data() };
		abl.list.mBuffers[1] = { 1, frames * 4, br.data() };
		AudioTimeStamp ts{};
		ts.mFlags = kAudioTimeStampSampleTimeValid;
		ts.mSampleTime = g_sampleTime;
		AudioUnitRenderActionFlags flags = 0;
		const OSStatus err = AudioUnitRender(g_au, &flags, &ts, 0, frames, &abl.list);
		g_sampleTime += frames;
		const float *l = static_cast<const float *>(abl.list.mBuffers[0].mData);
		const float *r = static_cast<const float *>(abl.list.mBuffers[1].mData);
		for (UInt32 i = 0; i < frames; ++i)
		{
			outL.push_back(err == noErr ? l[i] : 0.0f);
			outR.push_back(err == noErr ? r[i] : 0.0f);
		}
	}
	writeWav(std::string(base.UTF8String) + ".wav", outL, outR);
	[[NSFileManager defaultManager] moveItemAtPath:jobPath toPath:[base stringByAppendingPathExtension:@"done"] error:nil];
	std::printf("rendered %s (%.1f s)\n", base.lastPathComponent.UTF8String, double(total) / g_rate);
	std::fflush(stdout);
}

static NSView *makeView()
{
	UInt32 size = 0;
	Boolean writable = false;
	if (AudioUnitGetPropertyInfo(g_au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, &size, &writable) != noErr || size == 0)
		return nil;
	std::vector<uint8_t> buf(size);
	auto *info = reinterpret_cast<AudioUnitCocoaViewInfo *>(buf.data());
	if (AudioUnitGetProperty(g_au, kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global, 0, info, &size) != noErr)
		return nil;
	NSBundle *bundle = [NSBundle bundleWithURL:(__bridge NSURL *)info->mCocoaAUViewBundleLocation];
	Class factoryClass = [bundle classNamed:(__bridge NSString *)info->mCocoaAUViewClass[0]];
	id<AUCocoaUIBase> factory = [[factoryClass alloc] init];
	return [factory uiViewForAudioUnit:g_au withSize:NSMakeSize(1200, 700)];
}

int main(int argc, char **argv)
{
	@autoreleasepool
	{
		if (argc < 2)
		{
			std::fprintf(stderr, "usage: kchost JOBDIR\n");
			return 1;
		}
		NSString *jobDir = [NSString stringWithUTF8String:argv[1]];
		[[NSFileManager defaultManager] createDirectoryAtPath:jobDir withIntermediateDirectories:YES attributes:nil error:nil];

		AudioComponentDescription desc = { kAudioUnitType_MusicDevice, 'KLM1', 'KORG', 0, 0 };
		AudioComponent comp = AudioComponentFindNext(nullptr, &desc);
		if (!comp || AudioComponentInstanceNew(comp, &g_au) != noErr)
		{
			std::fprintf(stderr, "KORG's M1 (aumu KLM1 KORG) is not installed\n");
			return 1;
		}
		AudioStreamBasicDescription fmt{};
		fmt.mSampleRate = g_rate;
		fmt.mFormatID = kAudioFormatLinearPCM;
		fmt.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | kAudioFormatFlagIsNonInterleaved;
		fmt.mChannelsPerFrame = 2;
		fmt.mFramesPerPacket = 1;
		fmt.mBitsPerChannel = 32;
		fmt.mBytesPerFrame = fmt.mBytesPerPacket = 4;
		AudioUnitSetProperty(g_au, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &fmt, sizeof(fmt));
		UInt32 maxFrames = 512;
		AudioUnitSetProperty(g_au, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maxFrames, sizeof(maxFrames));
		if (AudioUnitInitialize(g_au) != noErr)
		{
			std::fprintf(stderr, "can't initialise the M1\n");
			return 1;
		}
		listParams();

		[NSApplication sharedApplication];
		[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
		NSView *view = makeView();
		NSRect frame = view ? view.frame : NSMakeRect(0, 0, 400, 100);
		NSWindow *window = [[NSWindow alloc] initWithContentRect:frame
		                                               styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskMiniaturizable
		                                                 backing:NSBackingStoreBuffered
		                                                   defer:NO];
		window.title = @"kchost: KORG M1 (reference renders)";
		if (view)
			window.contentView = view;
		[window center];
		[window makeKeyAndOrderFront:nil];
		[NSApp activateIgnoringOtherApps:YES];

		// jobs, one at a time, on the main thread (so the window and the renders never overlap)
		[NSTimer scheduledTimerWithTimeInterval:0.3 repeats:YES block:^(NSTimer *) {
			NSArray *files = [[[NSFileManager defaultManager] contentsOfDirectoryAtPath:jobDir error:nil]
			    sortedArrayUsingSelector:@selector(compare:)];
			for (NSString *f in files)
				if ([f.pathExtension isEqualToString:@"json"])
				{
					runJob([jobDir stringByAppendingPathComponent:f]);
					break;
				}
		}];
		std::printf("ready: jobs in %s\n", jobDir.UTF8String);
		std::fflush(stdout);
		[NSApp run];
	}
	return 0;
}
