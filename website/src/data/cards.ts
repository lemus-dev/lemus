// What the home page's cards and the header's Plugins menu show for each machine: its group, its
// panel picture and the clip its card plays. The rest comes from machines.ts.
import type { ImageMetadata } from 'astro';
import { machines, type Machine } from './machines';
import { shareImages } from './share';
import drumulator from '../assets/em-drums-d/panel.webp';

export type Group = 'synth' | 'drums' | 'fx';
export const groups: [Group, string][] = [['synth', 'Synths'], ['drums', 'Drum machines'], ['fx', 'Effects']];
// A type none of the groups knows stops the build, so a new kind of machine can't land under Synths.
const unknownType = (m: Machine): never => { throw new Error(`cards.ts: no group for ${m.slug}'s type "${m.type}"`); };

export const groupOf = (m: Machine): Group =>
  /drum/.test(m.type) ? 'drums'
  : /effect|pedal|preamp|reverb|delay|compressor|leveling|distortion|exciter/.test(m.type) ? 'fx'
  : /synth|workstation|sound module/.test(m.type) ? 'synth'
  : unknownType(m);

// The panel each card shows: the picture at the top of the machine's page.
export const cardImages: Record<string, ImageMetadata | string> = { ...shareImages, 'em-drums-d': drumulator };

// The first clip on each machine's page.
export const cardClips: Record<string, { src: string; title: string }> = {
  'ro-mono-303': { src: '/media/ro-mono-303/acidvoice-303_100.m4a', title: 'Cut off 100 %' },
  'ro-drums-909': { src: '/media/ro-drums-909/factory-song.m4a', title: 'Factory song' },
  'ro-drums-808': { src: '/media/ro-drums-808/rock.m4a', title: 'Rock' },
  'ac-digital-vc': { src: '/media/ac-digital-vc/pad-e73.m4a', title: 'PowerStrnJ' },
  'al-fx-quadgt': { src: '/media/al-fx-quadgt/p00.m4a', title: 'GUITARBYALESIS' },
  'ro-mono-101': { src: '/media/ro-mono-101/env-saw.m4a', title: 'ENV sweep' },
  'pr-dist-r': { src: '/media/pr-dist-r/guitar-crunch.m4a', title: 'Guitar, crunch' },
  'ob-poly-xp': { src: '/media/ob-poly-xp/strings.m4a', title: 'STRINGS1' },
  'no-mono-bsr': { src: '/media/no-mono-bsr/demo.m4a', title: 'The built-in demo' },
  'ko-mono-20': { src: '/media/ko-mono-20/bass.m4a', title: 'Bass' },
  'al-fx-quad': { src: '/media/al-fx-quad/p00.m4a', title: 'EQ+CRS+DLY+RVB' },
  'al-fx-quad2': { src: '/media/al-fx-quad2/p00.m4a', title: 'Concert Hall' },
  'lx-fx-v': { src: '/media/lx-fx-v/p01.m4a', title: 'Reflexion A' },
  'bb-exciter-362': { src: '/media/bb-exciter-362/both-7.m4a', title: 'Both at 7' },
  'te-comp-2a': { src: '/media/te-comp-2a/pocket-change.m4a', title: 'Pocket Change' },
  'al-comp-3630': { src: '/media/al-comp-3630/drums-bus.m4a', title: 'Drum bus' },
  'em-drums-d': { src: '/media/em-drums-d/seg45.m4a', title: 'Segment 45' },
  'ko-digital-1': { src: '/media/ko-digital-1/piano.m4a', title: "Piano 8'" },
  'al-drums-16': { src: '/media/al-drums-16/demo-song.m4a', title: 'The demo song' },
  'al-drums-16b': { src: '/media/al-drums-16b/demo-song.m4a', title: 'The demo song' },
  'ro-drums-606': { src: '/media/ro-drums-606/mambo.m4a', title: 'Mambo' },
  'mo-mono-mmd': { src: '/media/mo-mono-mmd/air.m4a', title: 'Bach, Air' },
  'se-mono-p1': { src: '/media/se-mono-p1/phunko-basso.m4a', title: 'Phunko Basso' },
  'em-digital-p1': { src: '/media/em-digital-p1/stereo-piano.m4a', title: 'Stereo Piano' },
  'ob-poly-1000': { src: '/media/ob-poly-1000/pad.m4a', title: 'Patch 380' },
  'em-drums-12': { src: '/media/em-drums-12/boom-bap-92.m4a', title: 'Boom bap, 92 BPM' },
  'ro-drums-707': { src: '/media/ro-drums-707/side-door.m4a', title: 'Side Door' },
  'ev-fx-3000': { src: '/media/ev-fx-3000/headlands.m4a', title: 'Headlands' },
  'ya-drums-30': { src: '/media/ya-drums-30/latchkey.m4a', title: 'Latchkey' },
  'ka-drums-100': { src: '/media/ka-drums-100/night-ferry.m4a', title: 'Night Ferry' },
};

// Released machines by group, oldest machine first.
export const byGroup = groups.map(([g, title]) => ({
  group: g,
  title,
  items: machines.filter((m) => m.release && m.nav && groupOf(m) === g).sort((a, b) => a.year - b.year),
}));
