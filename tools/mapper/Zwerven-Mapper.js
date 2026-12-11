// Zwerven Mapper, for Logic's Scripter (MIDI FX). Version 0.1.0. Adapted from the Tetrad Mapper (Tetrad 0.3.0).
//
// Zwerven sends Y (and, if switched on, X1, X2, X3) as 14-bit MIDI CC on MIDI channel 6 (unless you changed it):
//   Y   CC 20 (coarse) + 52 (fine)       X1  CC 21 + 53       X2  CC 22 + 54       X3  CC 23 + 55
// This script turns them into movements of knobs on any plugin BELOW it on the same channel strip (the instrument, or
// an audio effect).
//
// Setup, once per Mac (and again after each new version of this script):
//   Add Scripter in a MIDI FX slot below Zwerven, click "Open Script in Editor", delete everything, paste this whole
//   file, click "Run Script", close the editor, and in Scripter's preset menu choose "Save As..." and call it
//   "Zwerven Mapper". From then on it is in Scripter's preset menu.
// Per track:
//   Zwerven in a MIDI FX slot, Scripter with the "Zwerven Mapper" preset in a slot below it.
//   For each lane you want: pick a Source, open its Target menu, choose "Learn plug-in parameter" and move the knob
//   you want to modulate. Min and Max set the range the knob will sweep (Max below Min turns it upside down).
//
// Zwerven's CC messages (on its channel, these eight numbers only) stop here, so they never reach the instrument.
// Everything else passes through unchanged: Zwerven's notes, your notes, and every other plugin's CC. Two plugins on
// one track must use different CC channels; their mappers then sit one below the other.

var PluginParameters = [
    { name: "Zwerven MIDI channel", type: "lin", minValue: 1, maxValue: 16, numberOfSteps: 15, defaultValue: 6 }
];

var LANES = 8;
// This order is fixed: saved lanes keep their source.
var SOURCES = ["Off", "Y", "X1", "X2", "X3"];

for (var lane = 1; lane <= LANES; lane++) {
    PluginParameters.push({ name: "Lane " + lane + " source", type: "menu", valueStrings: SOURCES, defaultValue: 0 });
    PluginParameters.push({ name: "Lane " + lane + " target", type: "target" });
    PluginParameters.push({ name: "Lane " + lane + " min %", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 1000, defaultValue: 0 });
    PluginParameters.push({ name: "Lane " + lane + " max %", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 1000, defaultValue: 100 });
}

// For every CC number Zwerven uses: the Source it belongs to (index into SOURCES).
var COARSE_OF = [], FINE_OF = [];
(function () {
    var coarseNumbers = [20, 21, 22, 23];
    for (var s = 0; s < 4; s++) {
        COARSE_OF[coarseNumbers[s]] = 1 + s;
        FINE_OF[coarseNumbers[s] + 32] = 1 + s;
    }
})();

var channel = 6;
var laneSource = [], laneMin = [], laneMax = [], laneTarget = [], laneLast = [];
var coarse = [];
var ready = false;

for (var i = 0; i < LANES; i++) {
    laneSource.push(0); laneMin.push(0); laneMax.push(1); laneLast.push(-1);
    laneTarget.push("Lane " + (i + 1) + " target");
}
for (var j = 0; j < SOURCES.length; j++) coarse.push(64);

function readAll() {
    channel = Math.round(GetParameter("Zwerven MIDI channel"));
    for (var i = 0; i < LANES; i++) {
        laneSource[i] = Math.round(GetParameter("Lane " + (i + 1) + " source"));
        laneMin[i] = GetParameter("Lane " + (i + 1) + " min %") / 100;
        laneMax[i] = GetParameter("Lane " + (i + 1) + " max %") / 100;
        laneLast[i] = -1;
    }
    ready = true;
}

function ParameterChanged(index, value) {
    if (index == 0) { channel = Math.round(value); return; }
    var lane = Math.floor((index - 1) / 4), which = (index - 1) % 4;
    if (lane < 0 || lane >= LANES) return;
    if (which == 0) laneSource[lane] = Math.round(value);
    else if (which == 2) laneMin[lane] = value / 100;
    else if (which == 3) laneMax[lane] = value / 100;
    laneLast[lane] = -1;
}

function moveLanes(source, v) {
    for (var lane = 0; lane < LANES; lane++) {
        if (laneSource[lane] != source) continue;
        var x = laneMin[lane] + (laneMax[lane] - laneMin[lane]) * v;
        if (x == laneLast[lane]) continue;
        laneLast[lane] = x;
        var t = new TargetEvent();
        t.target = laneTarget[lane];
        t.value = x;
        t.send();
    }
}

function HandleMIDI(event) {
    if (!ready) readAll();
    if (event instanceof ControlChange && event.channel == channel) {
        var n = event.number, src = COARSE_OF[n];
        if (src !== undefined) {
            coarse[src] = event.value;              // wait for the fine part
            return;
        }
        src = FINE_OF[n];
        if (src !== undefined) {
            moveLanes(src, (coarse[src] * 128 + event.value) / 16383);
            return;
        }
    }
    event.send();
}
