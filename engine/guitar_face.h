// Made by guitar/scripts/guitar_face.py: do not edit.
#pragma once
// The main mic's places (12th fret, lower bout, 14th fret, far) and the pair's second mic: a, b, c, d, e, f
// in 1024ths, as op1f_move takes them (micline.svg's mic, turned and moved).
static const int GF_MIC[4][6] = { { 962, -350, 350, 962, 201126, 58235 }, { 962, -350, 350, 962, 75174, 82811 }, { 962, -350, 350, 962, 190233, 58235 }, { 625, -228, 228, 625, 269279, 106448 } };
static const int GF_MIC2[6] = { 962, -350, 350, 962, 75174, 100987 };
// The slider's bar for each first row shown: its scale and its move down, 1024ths.
static const int GF_BAR[9][2] = { { 394, 23631 }, { 394, 32295 }, { 394, 40960 }, { 394, 49625 }, { 394, 58289 }, { 394, 66954 }, { 394, 75618 }, { 394, 84283 }, { 394, 92948 } };
enum { GF_PRESETS = 13, GF_ROWS = 5, GF_ROW_DY = 23040, GF_GAP = 12,
       GF_METER_X = 26, GF_METER_Y0 = 64, GF_METER_Y1 = 176,
       GF_DOT_CX = 200704, GF_DOT_CY = 156160 };                 // the tuner's centre, 1024ths
