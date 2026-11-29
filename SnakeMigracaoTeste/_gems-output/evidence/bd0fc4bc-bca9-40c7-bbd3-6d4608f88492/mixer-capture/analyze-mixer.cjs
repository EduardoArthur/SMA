
const fs = require("node:fs");
const path = require("node:path");
const folder = "_gems-output/evidence/bd0fc4bc-bca9-40c7-bbd3-6d4608f88492/mixer-capture";
const wav = fs.readFileSync(path.join(folder, "snake-audio-smoke.wav"));
const log = fs.readFileSync(path.join(folder, "audio-smoke.log"), "utf8");
if (wav.toString("ascii", 0, 4) !== "RIFF" || wav.toString("ascii", 8, 12) !== "WAVE") throw Error("Invalid RIFF WAV");
let format, channels, rate, bits, data, length;
for (let offset = 12; offset + 8 <= wav.length;) {
  const type = wav.toString("ascii", offset, offset + 4);
  const size = wav.readUInt32LE(offset + 4);
  const start = offset + 8;
  if (type === "fmt ") {
    format = wav.readUInt16LE(start);
    channels = wav.readUInt16LE(start + 2);
    rate = wav.readUInt32LE(start + 4);
    bits = wav.readUInt16LE(start + 14);
  } else if (type === "data") {
    data = start;
    length = size;
  }
  offset = start + size + (size % 2);
}
if (format !== 1 || bits !== 16 || !channels || !rate || !data || length <= 0 || data + length > wav.length) throw Error("Unexpected mixer WAV format");
const frames = length / (channels * 2);
const duration = frames / rate;
const marks = {};
const marksUtc = {};
function parseTime(hours, minutes, seconds, millis) { return Number(hours) * 3600 + Number(minutes) * 60 + Number(seconds) + Number(millis) / 1000; }
for (const m of log.matchAll(/\[\d{4}\.\d{2}\.\d{2}-(\d{2})\.(\d{2})\.(\d{2}):(\d{3})\].*SNAKE AUDIO MARK ([\d.]+) (\w+)/g)) {
  marks[m[6]] = Number(m[5]);
  marksUtc[m[6]] = parseTime(...m.slice(1, 5));
}
const cues = Array.from(log.matchAll(/\[\d{4}\.\d{2}\.\d{2}-(\d{2})\.(\d{2})\.(\d{2}):(\d{3})\].*Queued (sfx_\w+) at gain (\d+\.\d+)/g), m =>
  ({ time: parseTime(...m.slice(1, 5)), name: m[5], gain: Number(m[6]) }));
function rms(from, to) {
  const a = Math.max(0, Math.round(from * rate));
  const b = Math.min(frames, Math.round(to * rate));
  if (!Number.isFinite(a + b) || b <= a) throw Error("Invalid RMS window " + from + " " + to);
  let squared = 0;
  for (let f = a; f < b; ++f) {
    for (let c = 0; c < channels; ++c) {
      const sample = wav.readInt16LE(data + (f * channels + c) * 2) / 32768;
      squared += sample * sample;
    }
  }
  return Math.sqrt(squared / ((b - a) * channels));
}
const mono = new Float64Array(Math.floor(duration * 1000));
for (let i = 0; i < mono.length; ++i) mono[i] = wav.readInt16LE(data + Math.floor(i * rate / 1000) * channels * 2);
function match(from, to, lagMin, lagMax) {
  let best = { correlation: -1, lag_seconds: 0 };
  const a = Math.floor(from * 1000);
  const b = Math.floor(to * 1000);
  for (let lag = Math.round(lagMin * 1000); lag <= Math.round(lagMax * 1000); ++lag) {
    let aa = 0, bb = 0, ab = 0;
    for (let i = a; i < b; ++i) {
      const x = mono[i], y = mono[i + lag];
      aa += x * x; bb += y * y; ab += x * y;
    }
    const correlation = ab / Math.sqrt(aa * bb);
    if (correlation > best.correlation) best = { correlation, lag_seconds: lag / 1000 };
  }
  return best;
}
function cueAt(name, mark) {
  const anchor = marksUtc[mark];
  const match = cues.find(c => c.name.startsWith(name) && c.time >= anchor - 0.01 && c.time < anchor + 0.8);
  return match ? { name: match.name, gain: match.gain, offset_seconds: Number((match.time - anchor).toFixed(3)) } : null;
}
const fruitMark = marks.sfx_only_fruit;
const death = marks.wall_death;
let deathBreak = null;
for (let t = death + 0.035; t <= death + 0.24; t += 0.005) {
  if (rms(t, t + 0.065) < 0.001) { deathBreak = t; break; }
}
if (deathBreak === null) throw Error("No continuous quiet interval after the wall collision");
let deathCueOnset = null;
for (let t = deathBreak + 0.065; t <= death + 0.55; t += 0.005) {
  if (rms(t, t + 0.02) > 0.005) { deathCueOnset = t; break; }
}
if (deathCueOnset === null) throw Error("No rendered death cue after the quiet interval");
const levels = {
  title_before_loop: rms(1.4, 4),
  title_after_loop: rms(29.65, 31.2),
  music_muted_before_fruit: rms(fruitMark - 0.45, fruitMark - 0.12),
  sfx_only_fruit: rms(fruitMark + 0.05, fruitMark + 0.36),
  sfx_muted_music: rms(marks.music_only_fruit + 0.02, marks.music_only_fruit + 0.38),
  both_muted_fruit: rms(marks.both_muted_fruit + 0.02, marks.both_muted_fruit + 0.42),
  death_freeze: rms(deathBreak, deathBreak + 0.065),
  death_bonk: rms(deathCueOnset + 0.025, deathCueOnset + 0.12),
  death_slide: rms(deathCueOnset + 0.28, deathCueOnset + 0.63)
};
const loopMatch = match(0.45, 1.50, 28.92, 29.27);
const songAfterMute = match(marks.music_only_fruit - loopMatch.lag_seconds + 0.02, marks.music_only_fruit - loopMatch.lag_seconds + 0.3,
  loopMatch.lag_seconds - 0.07, loopMatch.lag_seconds + 0.07);
const timings = {
  audible_chomp: cueAt("sfx_chomp", "sfx_only_fruit"),
  audible_pop: cueAt("sfx_pop", "sfx_only_fruit"),
  muted_chomp: cueAt("sfx_chomp", "music_only_fruit"),
  muted_pop: cueAt("sfx_pop", "music_only_fruit"),
  death_bonk: cueAt("sfx_bonk", "wall_death"),
  death_slide: cueAt("sfx_slide_down", "wall_death")
};
const near = (cue, time) => cue && Math.abs(cue.offset_seconds - time) < 0.08;
const checks = {
  real_audio_endpoint: log.includes("Using Audio Hardware Device") && log.includes("SNAKE AUDIO RECORDED"),
  music_survives_loop: levels.title_before_loop > 0.005 && levels.title_after_loop > 0.005 && loopMatch.correlation > 0.75,
  music_muted_while_sfx_audible: levels.music_muted_before_fruit < 0.001 && levels.sfx_only_fruit > 0.005 && timings.audible_chomp?.gain > 0 && timings.audible_pop?.gain > 0,
  sfx_muted_while_music_audible: levels.sfx_muted_music > 0.005 && songAfterMute.correlation > 0.75 && timings.muted_chomp?.gain === 0 && timings.muted_pop?.gain === 0,
  both_channels_muted: levels.both_muted_fruit < 0.001,
  chomp_and_pop_queued_in_order: near(timings.audible_chomp, 0) && near(timings.audible_pop, 0.05) && timings.audible_pop.offset_seconds > timings.audible_chomp.offset_seconds,
  death_break_and_cues_audible: levels.death_freeze < 0.001 && levels.death_bonk > 0.005 && levels.death_slide > 0.005 && near(timings.death_bonk, 0.3) && near(timings.death_slide, 0.45)
};
const report = { sample_rate_hz: rate, channels, bits_per_sample: bits, duration_seconds: duration, timeline_seconds: marks,
  normalized_rms: levels, rendered_death_break_seconds: deathBreak, rendered_death_cue_onset_seconds: deathCueOnset, title_loop: loopMatch, music_resume_correlation: songAfterMute, logged_cue_timing: timings, checks };
console.log(JSON.stringify(report, null, 2));
if (process.argv.includes("--record") && Object.values(checks).every(Boolean)) fs.writeFileSync(path.join(folder, "mixer-analysis.json"), JSON.stringify(report, null, 2) + "\n");
if (!Object.values(checks).every(Boolean)) process.exitCode = 1;
