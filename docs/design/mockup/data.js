'use strict';
/* Invented sample data. In the application these rows come from the C++ engine. */

let seed = 7;
const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
const pick = a => a[Math.floor(rnd() * a.length)];

const ARTISTS = ['Solar Drift', 'Mira Koss', 'Atlas Field', 'Nocturne Unit', 'Verdant', 'Kite & Anchor', 'Ossia'];
const WORDS = ['Glass', 'Horizon', 'Tidal', 'Ember', 'Orbit', 'Quiet', 'Signal', 'Lantern', 'Drift', 'Amber', 'Meridian', 'Hollow'];
const FORMATS = [['FLAC', 'flac', 940], ['MP3', 'mp3', 320], ['MP3', 'mp3', 128], ['AAC', 'm4a', 256], ['WAV', 'wav', 1411], ['MP3', 'mp3', 64]];
const ALAC = ['ALAC', 'm4a', 900];
const FOLDERS = ['/Music/Library', '/Music/Incoming', '/Volumes/USB/Sets'];

function spectrum(maxFreq) {
  const cut = maxFreq / 22050 * 32;
  return Array.from({ length: 32 }, (_, i) => i < cut ? Math.max(.08, 1 - i / 40 - rnd() * .25) : .03);
}

let nextId = 1;
function audioFile(artist, title, [format, ext, bitrate], folder, duration, group) {
  const f = {
    id: nextId++, artist, title, album: pick(WORDS) + ' ' + pick(['EP', 'Sessions', 'LP']), format, bitrate, folder,
    filename: `${artist} - ${title}.${ext}`, duration, group,
    size: +(duration * bitrate / 8 / 1000).toFixed(1),
    date: `202${Math.floor(rnd() * 6)}-0${1 + Math.floor(rnd() * 9)}-1${Math.floor(rnd() * 9)}`,
    samplerate: bitrate <= 64 ? 22050 : 44100,
    channels: bitrate <= 64 && rnd() > .5 ? 'Mono' : 'Stereo',
    clipping: rnd() > .75 ? Math.floor(rnd() * 400) : Math.floor(rnd() * 20),
    silence: Math.floor(rnd() * 4),
    absmean: +(.03 + rnd() * .09).toFixed(3),
    minstep: bitrate < 100 ? .00006 : .00003,
    absmax: +(rnd() > .85 ? .2 + rnd() * .1 : .8 + rnd() * .2).toFixed(3),
    maxfreq: bitrate >= 900 ? 21000 : bitrate >= 256 ? 19500 : bitrate >= 128 ? 16000 : 11000,
    clicks: Math.floor(rnd() * 3),
    year: String(2015 + Math.floor(rnd() * 10)), track: String(1 + Math.floor(rnd() * 12)), genre: pick(['Ambient', 'Techno', 'Psychill']), comment: '',
  };
  f.spectrogram = spectrum(f.maxfreq);
  return f;
}

const AUDIO_GROUPS = [];
const ANALYSIS = [];
for (let g = 0; g < 14; g++) {
  const artist = pick(ARTISTS), title = pick(WORDS) + ' ' + pick(WORDS), duration = 190 + Math.floor(rnd() * 300);
  const base = audioFile(artist, title, FORMATS[0], FOLDERS[0], duration, '');
  const dups = Array.from({ length: 1 + Math.floor(rnd() * 3) }, () => {
    const d = audioFile(artist, title, pick(FORMATS.slice(1)), pick(FOLDERS), duration + Math.floor(rnd() * 5) - 2, rnd() > .6 ? '#2' : '');
    d.content = 88 + Math.floor(rnd() * 12);
    d.tags = 70 + Math.floor(rnd() * 30);
    return d;
  });
  if (g % 2 === 0) Object.assign(dups[0], { content: 98, tags: 96 }); // near-identical copies
  // Showcase groups at the top: FLAC + MP3, FLAC + WAV + MP3, FLAC + M4A (AAC), FLAC + M4A (ALAC)
  const showcase = [[FORMATS[1]], [FORMATS[4], FORMATS[2]], [FORMATS[3]], [ALAC]][g];
  if (showcase) {
    dups.splice(0, dups.length, ...showcase.map(fmt => Object.assign(audioFile(artist, title, fmt, pick(FOLDERS), duration, ''), { content: 98, tags: 96 })));
  }
  AUDIO_GROUPS.push({ base, dups, open: true });
  ANALYSIS.push(base, ...dups);
}

const SELECTED_FOLDERS = [
  { path: '/Music/Library', group: 'None' },
  { path: '/Music/Incoming', group: '#2' },
  { path: '/Volumes/USB/Sets', group: 'None' },
];
