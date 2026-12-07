#!/usr/bin/env python3
"""Generate single-note arrangements from the public-domain Mutopia MIDI files."""
import math
from pathlib import Path
import mido

root = Path(__file__).resolve().parent.parent
files = [('elise', 'fur_elise.mid', 1), ('mozart', 'turkish_march.mid', 1), ('bach', 'bach_prelude.mid', 2)]

def convert(path, track):
    midi = mido.MidiFile(path)
    tempo_events = [(0, 500000)]
    for t in midi.tracks:
        tick = 0
        for m in t:
            tick += m.time
            if m.type == 'set_tempo': tempo_events.append((tick, m.tempo))
    tempo_events.sort()
    tempo_map = dict(tempo_events)
    changes = {}
    tick = 0
    for m in midi.tracks[track]:
        tick += m.time
        if m.type in ('note_on', 'note_off'):
            on = m.type == 'note_on' and m.velocity > 0
            changes.setdefault(tick, []).append((m.note, on))
    changes.setdefault(tick, [])
    for t in tempo_map: changes.setdefault(t, [])
    active = {}
    prev = 0
    tempo = 500000
    events = []
    last_pitch = None
    for pos in sorted(changes):
        if pos > prev:
            pitch = max(active, key=lambda n: (active[n][1], n)) if active else 0
            duration = round((pos - prev) * tempo / midi.ticks_per_beat)
            if events and pitch == last_pitch and not any(on for _, on in changes[prev]):
                events[-1] = (events[-1][0], events[-1][1] + duration)
            else:
                delay = round(1000000 / (8 * 440 * 2 ** ((pitch - 69) / 12))) if pitch else 0
                events.append((delay, duration))
            last_pitch = pitch
        for note, on in changes[pos]:
            if on: active[note] = (active.get(note, (0, pos))[0] + 1, pos)
            elif note in active:
                count, started = active[note]
                if count <= 1: del active[note]
                else: active[note] = (count - 1, started)
        if pos in tempo_map: tempo = tempo_map[pos]
        prev = pos
    return events

out = ['// Generated from public-domain Mutopia MIDI. See scores/SOURCES.md.\n']
for name, filename, track in files:
    events = convert(root / 'scores' / filename, track)
    out.append('static const Note %s_notes[] = {\n' % name)
    for i in range(0, len(events), 4):
        out.append('    ' + ', '.join('{%d, %d}' % x for x in events[i:i+4]) + ',\n')
    out.append('};\n')
    print(name, len(events), 'events', round(sum(d for _, d in events)/1e6, 1), 'seconds')
(root / 'songs.h').write_text(''.join(out))
