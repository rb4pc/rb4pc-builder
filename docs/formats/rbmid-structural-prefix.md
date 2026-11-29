# RBMID structural prefix

Version 0.2760.0 begins native `rbmid_pc` investigation with a bounded,
read-only parser for the format and lyrics prefix. It follows the independently
published field order in AmpForge's
[`RBMidReader`](https://github.com/SoffiMeower/AmpForge/blob/master/LibForge/LibForge/Midi/RBMidReader.cs),
but the RB4PC implementation is independent C++ and applies its own remaining-byte
checks before every read.

```text
rb4pc-rbmid-probe <input.rbmid_pc>
rb4pc-rbmid-probe <input.rbmid_pc> --inspect-prefix <report.json>
```

The prefix report records:

- the verified `0x10` RB4 or `0x2f` RBVR format word;
- the bounded lyrics-track count (maximum 10);
- each track name, lyric-entry count, first/last tick, and three still-unknown
  trailing fields;
- the total lyric count;
- the exact byte offset where the next `DrumFills` section begins;
- the number of bytes not yet interpreted.

## Corpus result

All 68 readable files in the current matching RBVR RBSong/MIDI evidence corpus
passed the new prefix parser. Every file uses format `0x2f`. Track counts range
from 2 to 8, distributed as 2×2, 3×7, 4×13, 6×7, 7×37, and 8×2. The corpus
contains 55,148 lyric/text entries in this section. Per-file counts range from
0 to 2,451, and the next-section offset ranges from 63 to 27,286 bytes.

Observed track names are `HARM1`, `HARM2`, `HARM3`, `PART BASS`, `PART DRUMS`,
`PART GUITAR`, `PART REAL_KEYS_X`, and `PART VOCALS`.

These results apply to the readable inner RBMID representation. They do not
identify or bypass the separate opaque outer layer previously observed on an
installed `angel3.rbmid_pc` extraction. The parser remains read-only, and the
unknown trailing fields retain neutral names until their meanings are supported
by additional evidence.