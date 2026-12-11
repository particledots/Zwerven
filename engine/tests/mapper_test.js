// Runs the real Scripter mapper script (tools/mapper/Zwerven-Mapper.js) with a stand-in for Logic's Scripter, fed by
// the engine's real MIDI stream (from zwerven_ccdump). Also chains it with copies of the Tetrad and Hillside mappers
// (tests/fixtures), in both orders, to show the plugins can share a track.
// Usage: ZWERVEN_CCDUMP=<path to zwerven_ccdump> node mapper_test.js <Zwerven-Mapper.js> <fixtures folder>

"use strict";
const fs = require("fs");
const path = require("path");
const vm = require("vm");
const { execFileSync } = require("child_process");

let checks = 0, failures = 0;
function expect(ok, what) { checks++; if (!ok) { failures++; if (failures < 30) console.log("FAIL: " + what); } }

const scriptText = fs.readFileSync(process.argv[2], "utf8");
const fixtures = process.argv[3];
const dumpExe = process.env.ZWERVEN_CCDUMP;
const OURS = new Set([20, 21, 22, 23, 52, 53, 54, 55]);

function readDump(seconds, channel) {
    const lines = execFileSync(dumpExe, [String(seconds), String(channel)], { maxBuffer: 1 << 28 }).toString().trim().split("\n");
    return lines.map(line => {
        const p = line.split(" ");
        return { sample: +p[0], kind: p[1], channel: +p[2], number: +p[3], value: +p[4] };
    });
}

function makeScripter(text, settings, passTo) {
    const out = { passed: [], targets: [] };
    class Event { send() { out.passed.push(this); if (passTo) passTo(this); } trace() {} }
    class ControlChange extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, number: 0, value: 0 }, o); } }
    class NoteOn extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, pitch: 60, velocity: 100 }, o); } }
    class NoteOff extends Event { constructor(o) { super(); Object.assign(this, { channel: 1, pitch: 60, velocity: 0 }, o); } }
    class TargetEvent { constructor() { this.target = ""; this.value = 0; } send() { out.targets.push({ target: this.target, value: this.value }); } }
    const values = {};
    const sandbox = {
        Event, ControlChange, NoteOn, NoteOff, TargetEvent, Math,
        GetParameter: (name) => { if (!(name in values)) throw new Error("GetParameter unknown name " + name); return values[name]; },
        Trace: () => {},
    };
    vm.createContext(sandbox);
    vm.runInContext(text, sandbox);
    const params = vm.runInContext("PluginParameters", sandbox);
    params.forEach(p => { if (p.type !== "target") values[p.name] = p.defaultValue !== undefined ? p.defaultValue : 0; });
    for (const [name, v] of Object.entries(settings)) {
        if (!(name in values)) throw new Error("test uses unknown setting " + name);
        values[name] = v;
    }
    return { sandbox, out, types: { ControlChange, NoteOn, NoteOff } };
}

function toEvent(s, e) {
    if (e.kind === "cc") return new s.types.ControlChange({ channel: e.channel, number: e.number, value: e.value });
    if (e.value > 0) return new s.types.NoteOn({ channel: e.channel, pitch: e.number, velocity: e.value });
    return new s.types.NoteOff({ channel: e.channel, pitch: e.number });
}

const lanes = {
    "Lane 1 source": 1, "Lane 2 source": 2, "Lane 3 source": 3, "Lane 4 source": 4,
    "Lane 5 source": 1, "Lane 5 min %": 100, "Lane 5 max %": 0,
};

// ---- 1. the mapper alone, on the engine's stream
const stream = readDump(20, 6);
const notes = stream.filter(e => e.kind === "note");
const ccs = stream.filter(e => e.kind === "cc");
expect(notes.length > 50, "the stream has notes (" + notes.length + ")");
expect(ccs.length > 400, "the stream has CC (" + ccs.length + ")");
const last = {}, coarseSeen = {};
for (const e of ccs) {
    expect(e.channel === 6 && OURS.has(e.number), "CC " + e.number + " on channel " + e.channel);
    if (e.number < 32) coarseSeen[e.number] = e.value;
    else last[e.number - 32] = (coarseSeen[e.number - 32] || 0) * 128 + e.value;
}
{
    const s = makeScripter(scriptText, lanes);
    for (const e of stream) s.sandbox.HandleMIDI(toEvent(s, e));
    const passedCc = s.out.passed.filter(e => e instanceof s.types.ControlChange);
    const passedNotes = s.out.passed.filter(e => !(e instanceof s.types.ControlChange));
    expect(passedCc.length === 0, "Zwerven's CC stopped at the mapper (" + passedCc.length + " passed)");
    expect(passedNotes.length === notes.length, "every note passes (" + passedNotes.length + " of " + notes.length + ")");
    for (let i = 0; i < Math.min(passedNotes.length, notes.length); i++)
        expect(passedNotes[i].pitch === notes[i].number && passedNotes[i].channel === notes[i].channel, "note " + i + " unchanged");
    const finals = {};
    for (const t of s.out.targets) finals[t.target] = t.value;
    const sources = [20, 21, 22, 23];
    for (let l = 0; l < 4; l++) {
        const want = last[sources[l]] / 16383;
        expect(Math.abs(finals["Lane " + (l + 1) + " target"] - want) < 1e-9, "lane " + (l + 1) + " ends at the last value sent");
    }
    expect(Math.abs(finals["Lane 5 target"] - (1 - last[20] / 16383)) < 1e-9, "lane 5 (Y upside down)");
    expect(s.out.targets.length > 400, "the knobs moved (" + s.out.targets.length + ")");
}

// ---- 2. the mapper on another channel takes nothing
{
    const s = makeScripter(scriptText, Object.assign({ "Zwerven MIDI channel": 7 }, lanes));
    for (const e of stream) s.sandbox.HandleMIDI(toEvent(s, e));
    expect(s.out.targets.length === 0, "channel 7 mapper moves nothing");
    expect(s.out.passed.length === stream.length, "channel 7 mapper passes everything");
}

// ---- 3. sharing a track: Tetrad (channel 12) and Hillside (channel 16) mappers, before and after
{
    const other = [];
    for (let i = 0; i < 200; i++) {
        other.push({ kind: "cc", channel: 12, number: 2, value: i % 128 }, { kind: "cc", channel: 12, number: 34, value: (i * 7) % 128 });
        other.push({ kind: "cc", channel: 16, number: 3, value: i % 128 }, { kind: "cc", channel: 6, number: 74, value: i % 128 });
    }
    const mixed = [];
    for (let i = 0; i < stream.length; i++) { mixed.push(stream[i]); if (i < other.length) mixed.push(other[i]); }
    for (const order of [0, 1]) {
        const tetrad = fs.readFileSync(path.join(fixtures, "Tetrad-Mapper.js"), "utf8");
        const hillside = fs.readFileSync(path.join(fixtures, "Hillside-Mapper.js"), "utf8");
        const sink = [];
        // each scripter gets the event as its own object (as Logic hands each Scripter a fresh event)
        const convert = (s, e) => e.number !== undefined
            ? new s.types.ControlChange({ channel: e.channel, number: e.number, value: e.value })
            : (e.velocity > 0 ? new s.types.NoteOn({ channel: e.channel, pitch: e.pitch, velocity: e.velocity })
                              : new s.types.NoteOff({ channel: e.channel, pitch: e.pitch }));
        const last2 = makeScripter(order === 0 ? scriptText : hillside, order === 0 ? lanes : {}, (e) => sink.push(e));
        const mid = makeScripter(tetrad, { "Lane 1 source": 1 }, (e) => last2.sandbox.HandleMIDI(convert(last2, e)));
        const first = makeScripter(order === 0 ? hillside : scriptText, order === 0 ? {} : lanes, (e) => mid.sandbox.HandleMIDI(convert(mid, e)));
        for (const e of mixed) first.sandbox.HandleMIDI(toEvent(first, e));
        const zw = order === 0 ? last2 : first;
        const ours = sink.filter(e => e.number !== undefined && e.channel === 6 && OURS.has(e.number));
        expect(ours.length === 0, "order " + order + ": Zwerven CC reached the instrument (" + ours.length + ")");
        const kept74 = sink.filter(e => e.number === 74 && e.channel === 6).length;
        expect(kept74 === 200, "order " + order + ": other CC on channel 6 passes (" + kept74 + ")");
        expect(zw.out.targets.length > 400, "order " + order + ": Zwerven lanes still move");
        expect(mid.out.targets.length > 0, "order " + order + ": the Tetrad mapper still gets its CC");
        const notesOut = sink.filter(e => e.pitch !== undefined).length;
        expect(notesOut === notes.length, "order " + order + ": every note reaches the instrument (" + notesOut + ")");
    }
}

console.log("mapper tests: " + checks + " checks, " + failures + " failures" + (failures === 0 ? " - all checks passed" : ""));
process.exit(failures === 0 ? 0 : 1);
