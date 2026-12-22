// Summarises MP_MODEL_LOG: per model (id >> 17 with its slot data), frames seen, parts, frames with own parts and why.
import fs from 'node:fs';
import readline from 'node:readline';
const [file, from = '0', to = '1e12'] = process.argv.slice(2);
const lo = Number(from), hi = Number(to);
const models = new Map();
const rl = readline.createInterface({ input: fs.createReadStream(file) });
const spreads = new Map();
for await (const line of rl) {
  if (line.startsWith('S ')) {
    const [, f, id, , by] = line.split(' ');
    if (+f < lo || +f > hi) continue;
    const k = (parseInt(id, 16) >>> 17).toString(16);
    const kb = (parseInt(by, 16) >>> 17).toString(16);
    const key = `${k}<-${kb}`;
    spreads.set(key, (spreads.get(key) ?? 0) + 1);
    continue;
  }
  if (!line.startsWith('P ')) continue;
  const p = line.split(' ');
  const f = +p[1];
  if (f < lo || f > hi) continue;
  const id = parseInt(p[2], 16);
  const kv = Object.fromEntries(p.slice(3).map((s) => s.split('=')));
  const key = `${(id >>> 17).toString(16)} d=${kv.d}`;
  let m = models.get(key);
  if (!m) models.set(key, m = { frames: new Set(), ownFrames: new Set(), parts: new Set(), why: {}, maxdeg: 0, r: 0, first: f, last: f });
  m.frames.add(f); m.parts.add(id); m.last = f; m.r = +kv.r;
  if (kv.own === '1') {
    m.ownFrames.add(f);
    for (const w of ['far', 'blink', 'pass', 'sign', 'cut']) if (kv[w] === '1') m.why[w] = (m.why[w] ?? 0) + 1;
    if (kv.paired === '0') m.why.unpaired = (m.why.unpaired ?? 0) + 1;
    if (kv.far === '0' && kv.blink === '0' && kv.pass === '0' && kv.sign === '0' && kv.cut === '0' && kv.paired === '1') m.why.spread = (m.why.spread ?? 0) + 1;
  }
  if (kv.far === '1') m.maxdeg = Math.max(m.maxdeg, +kv.deg);
}
const rows = [...models.entries()].filter(([, m]) => m.frames.size > 20)
  .sort((a, b) => b[1].ownFrames.size / b[1].frames.size - a[1].ownFrames.size / a[1].frames.size);
for (const [k, m] of rows.slice(0, 40)) {
  console.log(`${k} frames ${m.frames.size} (${m.first}-${m.last}) parts ${m.parts.size} ownFrames ${m.ownFrames.size} why ${JSON.stringify(m.why)} maxFarDeg ${m.maxdeg.toFixed(0)} r ${m.r}`);
}
console.log('spreads:', [...spreads.entries()].sort((a, b) => b[1] - a[1]).slice(0, 20).map(([k, v]) => `${k}:${v}`).join(' '));
