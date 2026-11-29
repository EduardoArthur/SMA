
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

function waveSource(name) {
  const copy = process.argv[2] || "../snake-godot/assets/audio/sfx";
  const f = fs.readFileSync(path.join(copy, name + ".wav"));
  let sourceRate, sourceData, sourceFrames;
  for(let off=12;off+8<=f.length;) {
    const type=f.toString("ascii",off,off+4), bytes=f.readUInt32LE(off+4);
    if(type==="fmt "){ if(f.readUInt16LE(off+8)!==1 || f.readUInt16LE(off+10)!==1 || f.readUInt16LE(off+22)!==16) throw Error("Unexpected source PCM"); sourceRate=f.readUInt32LE(off+12);}
    if(type==="data"){sourceData=off+8;sourceFrames=bytes/2;break;}
    off+=8+bytes+(bytes%2);
  }
  const samples=new Float32Array(sourceFrames);
  for(let i=0;i<samples.length;i++) samples[i]=f.readInt16LE(sourceData+i*2)/32768;
  return {sourceRate,samples};
}
const clock=4000;
const mixed=new Float32Array(Math.floor(duration*clock));
for(let i=0;i<mixed.length;i++) mixed[i]=wav.readInt16LE(data+Math.floor(i*rate/clock)*channels*2)/32768;
function findCue(sourceName, left, right, pitchMin, pitchMax, bodySeconds, residual) {
  const source=waveSource(sourceName);
  const mix=residual || mixed;
  let best={ score:0 };
  for(let p=pitchMin;p<=pitchMax+0.000001;p+=0.001){
    const skew=p*source.sourceRate/clock;
    const n=Math.floor(Math.min(source.samples.length/skew,clock*bodySeconds))-1;
    const template=new Float32Array(n);
    let templateEnergy=0;
    for(let i=0;i<n;i++){
      const x=skew*i, xi=Math.floor(x);
      const y=source.samples[xi]+(source.samples[xi+1]-source.samples[xi])*(x-xi);
      template[i]=y;templateEnergy+=y*y;
    }
    for(let j=Math.floor(left*clock);j<=right*clock;j++){
      let xy=0,y2=0;
      for(let i=0;i<n;i++){const y=mix[j+i];xy+=template[i]*y;y2+=y*y;}
      const score=xy/Math.sqrt(templateEnergy*y2);
      if(score>best.score) best={score,start:j/clock, pitch:p, gain:xy/templateEnergy};
    }
  }
  return best;
}
function subtract(sourceName,best,start,end) {
  const {sourceRate,samples}=waveSource(sourceName);
  const residual=new Float32Array(mixed);
  for(let i=Math.round(start*clock);i<Math.round(end*clock);i++){
    const x=(i/clock-best.start)*sourceRate*best.pitch, j=Math.floor(x);
    if(j>=0 && j+1<samples.length) residual[i]-=(samples[j]+(samples[j+1]-samples[j])*(x-j))*best.gain;
  }
  return residual;
}
const fruit=marks.sfx_only_fruit, death=marks.wall_death;
const chompName=cueAt("sfx_chomp","sfx_only_fruit").name;
const chomp=findCue(chompName,fruit-0.14,fruit+0.25,.92,1.08,.22);
const residual=subtract(chompName,chomp,fruit-0.2,fruit+0.58);
const pop=findCue("sfx_pop",chomp.start+0.025,chomp.start+0.08,.90,1.10,.17,residual);
const bonk=findCue("sfx_bonk",death+0.0,death+0.42,1,1,.23);
const deathResidual=subtract("sfx_bonk",bonk,death-0.1,death+1.2);
const slide=findCue("sfx_slide_down",bonk.start+0.10,bonk.start+0.21,1,1,.52,deathResidual);
const popOffset = pop.start - chomp.start;
const slideOffset = slide.start - bonk.start;
const passes = [chomp, pop, bonk, slide].every(cue => cue.score >= 0.8)
  && Math.abs(popOffset - 0.05) < 0.035 && Math.abs(slideOffset - 0.15) < 0.05;
const report = { analysis_sample_rate_hz: clock, chomp_source: chompName, chomp, pop, bonk, slide,
  rendered_pop_after_chomp_seconds: popOffset, rendered_slide_after_bonk_seconds: slideOffset, passes };
console.log(JSON.stringify(report,null,2));
if (passes) fs.writeFileSync(path.join(folder,"cue-waveform-matches.json"), JSON.stringify(report,null,2)+"\n");
if (!passes) process.exitCode = 1;
