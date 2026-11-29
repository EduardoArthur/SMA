const fs = require("node:fs");
const path = require("node:path");
const targetFolder = process.argv[2];
const sourceAssets = process.argv[3];
const earlierUnreal = process.argv[4];
const clock = 4000;

function pcm(file) {
  const bytes = fs.readFileSync(file);
  if (bytes.toString("ascii", 0, 4) !== "RIFF" || bytes.toString("ascii", 8, 12) !== "WAVE") throw Error("Not WAV: " + file);
  let format, channels, rate, bits, byteOffset, size;
  for (let pos = 12; pos + 8 <= bytes.length;) {
    const name = bytes.toString("ascii", pos, pos + 4);
    const length = bytes.readUInt32LE(pos + 4);
    const content = pos + 8;
    if (name === "fmt ") {
      format = bytes.readUInt16LE(content);
      channels = bytes.readUInt16LE(content + 2);
      rate = bytes.readUInt32LE(content + 4);
      bits = bytes.readUInt16LE(content + 14);
    }
    if (name === "data") { byteOffset = content; size = length; }
    pos = content + length + (length % 2);
  }
  if (format !== 1 || bits !== 16 || !size || byteOffset + size > bytes.length) throw Error("Unexpected PCM: " + file);
  const frames = size / (channels * 2);
  return { rate, channels, frames, sample: f => bytes.readInt16LE(byteOffset + f * channels * 2) / 32768 };
}

let mixed = pcm(path.join(targetFolder, "godot-mixer-capture.wav"));
let track = Float32Array.from({length: Math.floor(mixed.frames / mixed.rate * clock)},
  (_, i) => mixed.sample(Math.floor(i * mixed.rate / clock)));
const stock = new Map();
function source(relative) {
  if (!stock.has(relative)) stock.set(relative, pcm(path.join(sourceAssets, relative + ".wav")));
  return stock.get(relative);
}
function interpolate(wave, position) {
  const sample = Math.floor(position);
  if (sample < 0 || sample + 1 >= wave.frames) return 0;
  const fraction = position - sample;
  return (1 - fraction) * wave.sample(sample) + fraction * wave.sample(sample + 1);
}
function match(key, left, right, pitchMin, pitchMax, seconds, input = track) {
  const wave = source(key);
  let best = { score: 0 };
  for (let p = Math.round(pitchMin * 1000); p <= Math.round(pitchMax * 1000); ++p) {
    const pitch = p / 1000;
    const count = Math.floor(Math.min(seconds * clock, (wave.frames - 1) * clock / (wave.rate * pitch)));
    const template = Float32Array.from({length: count}, (_, i) => interpolate(wave, i * wave.rate * pitch / clock));
    const power = template.reduce((sum, sample) => sum + sample * sample, 0);
    for (let start = Math.floor(left * clock); start <= Math.floor(right * clock); ++start) {
      let dot = 0, inPower = 0;
      for (let i = 0; i < count; ++i) {
        const x = input[start + i];
        dot += x * template[i];
        inPower += x * x;
      }
      const score = dot / Math.sqrt(inPower * power);
      if (score > best.score) best = { key, score, start: start / clock, pitch, gain: dot / power };
    }
  }
  return best;
}
function subtract(cue) {
  const wave = source(cue.key);
  const residual = new Float32Array(track);
  for (let i = Math.floor(cue.start * clock); i < Math.min(track.length, (cue.start + wave.frames / wave.rate / cue.pitch) * clock); ++i) {
    residual[i] -= cue.gain * interpolate(wave, (i / clock - cue.start) * wave.rate * cue.pitch);
  }
  return residual;
}
function rms(start, end) {
  let power = 0;
  const a = Math.floor(start * clock), b = Math.floor(end * clock);
  for (let i = a; i < b; ++i) power += track[i] * track[i];
  return Math.sqrt(power / (b - a));
}
const lines = fs.readFileSync(path.join(targetFolder, "godot-mixer.stdout.txt"), "utf8").split(/\r?\n/);
const events = lines.filter(line => line.startsWith("{")).map(line => JSON.parse(line));
const mark = name => events.find(node => node.event === name).wall_elapsed;
const fruit = mark("fruit_eaten");
const chomp = ["a", "b", "c"].map(id => match("sfx/sfx_chomp_" + id, fruit - .30, fruit + .18, .92, 1.08, .18))
  .sort((a, b) => b.score - a.score)[0];
const pop = match("sfx/sfx_pop", chomp.start + .015, chomp.start + .09, .90, 1.10, .09, subtract(chomp));
const death = mark("died");
const bonk = match("sfx/sfx_bonk", death + .01, death + .43, 1, 1, .23);
const slide = match("sfx/sfx_slide_down", bonk.start + .10, bonk.start + .21, 1, 1, .38, subtract(bonk));
const later = [
  ["near_miss", "sfx/sfx_gasp", .95, 1.05],
  ["milestone_reached", "sfx/sfx_milestone", 1, 1],
  ["speed_changed", "sfx/sfx_speed_up", .95, 1.05],
  ["ordinary jingle", "music/jingle_game_over", 1, 1],
  ["new best jingle", "music/jingle_new_best", 1, 1],
  ["perfect jingle", "music/jingle_perfect", 1, 1]
].map(([event, key, low, high]) => match(key, mark(event) - .32, mark(event) + .16, low, high, .17));
const unreal = JSON.parse(fs.readFileSync(earlierUnreal, "utf8"));
const popGap = pop.start - chomp.start;
const slideGap = slide.start - bonk.start;
const silentMark = events.find(node => node.event === "mixer" && !node.details.music && !node.details.sfx).wall_elapsed;
const musicMark = events.find(node => node.event === "mixer" && node.details.music && !node.details.sfx).wall_elapsed;
const data = {
  godot: {
    sampleRate: mixed.rate, channels: mixed.channels,
    chomp, pop, bonk, slide, other_matches: later,
    music_only_rms: rms(musicMark + .16, musicMark + .48),
    both_muted_rms: rms(silentMark + .16, silentMark + .48),
    pop_after_chomp: popGap, slide_after_bonk: slideGap,
  },
  unreal: {
    pop_after_chomp: unreal.rendered_pop_after_chomp_seconds,
    slide_after_bonk: unreal.rendered_slide_after_bonk_seconds,
    prior_matches_passed: unreal.passes
  },
  differences: {
    pop_after_chomp: Math.abs(popGap - unreal.rendered_pop_after_chomp_seconds),
    slide_after_bonk: Math.abs(slideGap - unreal.rendered_slide_after_bonk_seconds)
  },
  observation: "Waveform matches use cue-to-cue differences. Neither recording aligns its sample clock to the gameplay event clock closely enough for an absolute event-to-onset result."
};
const freshLog = fs.readFileSync(path.join(targetFolder, "unreal-mixer.log"), "utf8");
const ueMarks = Object.fromEntries(Array.from(freshLog.matchAll(/AUDIO EQUIVALENCE ([\d.]+) (\w+)/g), m => [m[2], Number(m[1])]));
mixed = pcm(path.join(targetFolder, "unreal-mixer-capture.wav"));
track = Float32Array.from({length: Math.floor(mixed.frames / mixed.rate * clock)},
  (_, i) => mixed.sample(Math.floor(i * mixed.rate / clock)));
function ueMatch(event, cue, pitchMin = 1, pitchMax = 1, seconds = .17, before = .30, after = .22) {
  const at = ueMarks[event];
  return {event, ...match(cue, at - before, at + after, pitchMin, pitchMax, seconds)};
}
const ueChomp = ["a", "b", "c"].map(id => ueMatch("fruit_eaten", "sfx/sfx_chomp_" + id, .92, 1.08))
  .sort((a, b) => b.score - a.score)[0];
const uePop = {event: "fruit_eaten", ...match("sfx/sfx_pop", ueChomp.start + .015, ueChomp.start + .09, .90, 1.10, .09, subtract(ueChomp))};
const ueBonk = ueMatch("died", "sfx/sfx_bonk", 1, 1, .17, .04, .50);
const ueSlide = {event: "died", ...match("sfx/sfx_slide_down", ueBonk.start + .09, ueBonk.start + .21, 1, 1, .38, subtract(ueBonk))};
const ueMatches = [
  ueChomp, uePop, ueBonk, ueSlide,
  ueMatch("near_miss", "sfx/sfx_gasp", .95, 1.05),
  ueMatch("milestone_reached", "sfx/sfx_milestone"),
  ueMatch("speed_changed", "sfx/sfx_speed_up", .95, 1.05),
  ueMatch("ordinary_jingle", "music/jingle_game_over", 1, 1, .30),
  ueMatch("new_best_jingle", "music/jingle_new_best", 1, 1, .30, .55, .16),
  ueMatch("perfect_jingle", "music/jingle_perfect", 1, 1, .50)
];
data.fresh_unreal = {
  sampleRate: mixed.rate, channels: mixed.channels, waveSeconds: mixed.frames / mixed.rate,
  wallSeconds: ueMarks.recording_stop - ueMarks.recording_start,
  matches: ueMatches.map(m => ({...m, wallMark: ueMarks[m.event], waveformStartMinusWallMark: m.start - ueMarks[m.event]})),
  pop_after_chomp: uePop.start - ueChomp.start,
  slide_after_bonk: ueSlide.start - ueBonk.start,
  music_only_sample_window: [7.62, 7.96], music_only_rms: rms(7.62, 7.96),
  both_muted_sample_window: [8.12, 8.42], both_muted_rms: rms(8.12, 8.42)
};
data.reliability = {
  supported_match: "A correlation of at least 0.8 identifies a cue in isolation or after subtracting a matched overlapping cue.",
  clock: "The fresh Unreal recording duration and wall duration differ by about 0.38 s. The residual between waveform time and wall time changes across independently identified cues. A constant correction cannot support the plan's 0.08 s absolute event-to-onset tolerance.",
  use: "Weak correlations are retained as estimates and are excluded from conclusions. Relative offsets between well-identified cues within one recording remain useful."
};
fs.writeFileSync(path.join(targetFolder, "audio-waveform-comparison.json"), JSON.stringify(data, null, 2) + "\n");
console.log(JSON.stringify(data, null, 2));
