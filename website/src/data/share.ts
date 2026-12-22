// The picture a page shows when its link is shared (og:image): its machine's panel, the same one
// at the top of the machine's page, keyed by the page's `current`. Every other page shares the 303.
import type { ImageMetadata } from 'astro';
import vc from '../assets/ac-digital-vc/panel.webp';
import quad from '../assets/al-fx-quad/panel.webp';
import quad2 from '../assets/al-fx-quad2/panel.webp';
import vortex from '../assets/lx-fx-v/panel.webp';
import bbe362 from '../assets/bb-exciter-362/panel.webp';
import la2a from '../assets/te-comp-2a/panel.webp';
import a3630 from '../assets/al-comp-3630/panel.webp';
import h3000 from '../assets/ev-fx-3000/panel.webp';
import proteus from '../assets/em-digital-p1/panel.webp';
import matrix1000 from '../assets/ob-poly-1000/panel.webp';
import quadgt from '../assets/al-fx-quadgt/panel.webp';
import rat from '../assets/pr-dist-r/panel.webp';
import tr808 from '../assets/ro-drums-808/voice-mode.webp';
import tr909 from '../assets/ro-drums-909/voice-mode.webp';

export const defaultShareImage = '/media/ro-mono-303/voice-mode.png';

export const shareImages: Record<string, ImageMetadata | string> = {
  'ro-mono-303': defaultShareImage,
  'ro-mono-101': '/media/ro-mono-101/voice-mode.png',
  'ro-drums-808': tr808,
  'ro-drums-909': tr909,
  'ac-digital-vc': vc,
  'al-fx-quad': quad,
  'al-fx-quad2': quad2,
  'lx-fx-v': vortex,
  'bb-exciter-362': bbe362,
  'te-comp-2a': la2a,
  'al-comp-3630': a3630,
  'ev-fx-3000': h3000,
  'al-fx-quadgt': quadgt,
  'pr-dist-r': rat,
  'ob-poly-xp': '/media/ob-poly-xp/panel.png',
  'ko-mono-20': '/media/ko-mono-20/panel.png',
  'no-mono-bsr': '/media/no-mono-bsr/panel.png',
  'ko-digital-1': '/media/ko-digital-1/panel.png',
  'al-drums-16': '/media/al-drums-16/panel.png',
  'al-drums-16b': '/media/al-drums-16b/panel.png',
  'ro-drums-606': '/media/ro-drums-606/panel.png',
  'mo-mono-mmd': '/media/mo-mono-mmd/panel.png',
  'se-mono-p1': '/media/se-mono-p1/panel.png',
  'em-digital-p1': proteus,
  'ob-poly-1000': matrix1000,
  'em-drums-12': '/media/em-drums-12/panel.png',
  'ro-drums-707': '/media/ro-drums-707/panel.png',
  'ya-drums-30': '/media/ya-drums-30/panel.png',
  'ka-drums-100': '/media/ka-drums-100/panel.png',
};
