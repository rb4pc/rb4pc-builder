# Integrated runtime session

Version 0.9.0 creates one startup boundary for the previously separate pieces.
`RuntimeSession` validates the HDR/ARK source, builds the conversion inventory,
mounts the read-only VFS, discovers assets by prefix, and instantiates validated
WAVE metadata through the runtime loader.

The `rb4pc-runtime` probe reports whether the source is ready, how many records
are mounted, how many RIFF records are currently understood, and up to five PCM
WAVE samples under an optional prefix. No window, renderer, audio device,
controller input, gameplay loop, or proprietary executable code is present.

## Complete headless song session

Version 0.47.0 joins the standard-MIDI expert guitar chart, streaming compatible
MOGG decoder, metadata-driven stem mixer, frame transport, and five-fret
gameplay in one verifier. It advances gameplay from completed audio frames and
uses exact-timestamp deterministic autoplay to expose synchronization errors.

The matching `abcdefu` reference completed 1,905 audio blocks and 7,799,738
frames (176.865 seconds). All 657 expert guitar chords were hit for 65,700
points with zero misses; PCM remained finite, and both transport and gameplay
reported completion. This proves a full headless session, not yet interactive
human play or hardware audio completion.

## Interactive audio-clocked session

Version 0.48.0 introduces `rb4pc-song-play`. The Windows audio backend runs on a
cancellable worker while the window thread polls XInput slot zero and renders
the highway. Only completed device frames advance `FiveFretSession`; wall-clock
time is not used as a competing gameplay clock. Buffers are 1,024 frames
(approximately 23.2 ms at 44.1 kHz), below the provisional 100 ms hit window.

Closing the window requests cancellation, resets queued `waveOut` buffers, and
joins the audio worker. Pause input is disabled in this entry point because
pausing gameplay without pausing the device would violate synchronization.
Compilation and deterministic subsystems are automated; a human/device run is
still required before claiming hardware-interactive validation.

## Verified song library

Version 0.53.0 scans the conventional `songs/` directory in short-name order.
Each child is resolved and hash-verified independently. Invalid entries include
their diagnostic error and do not prevent valid songs from loading. This is the
runtime data model for the upcoming song browser; it does not ingest any song
content into the executable or repository.

Version 0.54.0 connects this model to a controller-driven graphical launcher.
Only integrity-valid entries participate in wrapped D-pad selection; invalid
entries remain visible as diagnostics. A launches the selected song and B exits.
The reusable interactive-session function allows the launcher to return a
result without spawning a second executable or shell command.

Version 0.55.0 connects the session's Menu-button pause state to `waveOutPause`
and `waveOutRestart`. The audio worker continues checking cancellation while
paused, and completed device frames remain the only gameplay time source. This
supersedes the deliberately disabled pause behavior in v0.48.0.

Version 0.56.0 connects gameplay results to the metadata-declared guitar stem.
The mixer obtains a thread-safe configuration for each decoded output block:
the first miss while audible lowers guitar to 0.25, and a later hit restores it
to 1.0. The backing, drum, bass, and vocal stems are unchanged.

Version 0.10.0 adds a machine-readable diagnostic report whose capability flags
explicitly keep audio playback, rendering, and gameplay false until those
subsystems genuinely exist.

## Xbox controller and Stratocaster discovery

Physical XInput capture observed A, B, Y, X, RB, D-pad Up and Down, and
both strum directions while A + RB were held. In interactive play of
Só Os Loucos Sabem on Hard, the controller produced 122 chord hits
and 9,200 points. Hits involving each fret were A 65, B 36, Y 54, X 32,
and RB 57. Chords can contribute to multiple fret counts.

The input probe reports the XInput subtype at startup. Treat it as a
device-class hint, not hardware identity. A guitar subtype alone cannot
confirm a Stratocaster, and a mapper may expose an instrument as a
standard gamepad. XInput supplies the mapped button states consumed by
the current five-fret session. For a backend that exposes instrument
identity, collect the vendor and product IDs and supported reports before
choosing a model-specific mapping. A synthetic device record can exercise
classification and input routing once a model profile has documented
identifiers. Receiver pairing and physical report layout require a
hardware test.

The Xbox One package registers MadCatz.Xbox.Guitar.Stratocaster as an
in-process class, and the DLL contains Xbox GIP controller interfaces.
This establishes the console-side class, but provides no verified
identity or input stream for this instrument on the Windows test host.
The RB4InstrumentMapper project documents a separate route through an
Xbox wireless receiver and virtual controller. Direct GameInput
enumeration of this guitar on Windows remains an open test.

- [Microsoft XInput capabilities](https://learn.microsoft.com/en-us/windows/win32/api/xinput/ns-xinput-xinput_capabilities)
- [Microsoft GameInput device identification](https://learn.microsoft.com/en-us/xbox/gdk/docs/reference/input/gameinput/interfaces/igameinputdevice/igameinputdevice)
- [RB4InstrumentMapper hardware setup](https://github.com/TheNathannator/RB4InstrumentMapper#readme)

### Simulated Stratocaster and Windows GameInput probe

The simulated console class MadCatz.Xbox.Guitar.Stratocaster scored
10 hits and zero misses in FiveFretSession, one hit per fret and strum
direction. Holding a strum did not generate a second hit.

Run rb4pc-input-probe --simulate-gameinput to exercise the same VID/PID
matcher used by the Windows probe. The five fixtures cover the Mad Catz
Xbox One Stratocaster (0738:4161), drum kit, legacy adapter, identical
product ID under a different vendor, and missing IDs. All five passed.

Run rb4pc-input-probe --gameinput to enumerate connected Windows
devices and label a matching guitar. On the test PC, GameInput
reported one device (20D6:4001), which the probe left unlabeled.
The probe uses the system GameInput DLL and has no effect on gameplay
routing. Detection of a physical Stratocaster and decoding its reports
remain to be tested with the guitar and receiver.

- [SDL Xbox One instrument identifiers](https://github.com/libsdl-org/SDL/blob/main/src/joystick/usb_ids.h)

GameInput enumeration now runs when the interactive runtime starts a
song. With --simulate-stratocaster, the song player validates the
synthetic VID/PID with the same matcher and feeds controller states into
the normal audio-clocked gameplay session. On the Hard chart of
Só Os Loucos Sabem it reached both strum directions on all five frets
after 10.069 seconds, with 26 hits and zero misses. The test exits once
that coverage is reached. The simulated states represent mapped input,
rather than captured GIP reports from physical hardware.

### Stratocaster GIP controls

The Hard chart of Só Os Loucos Sabem verified all five frets in both
strum directions from simulated GIP 0x20 payloads. The audio-clocked
session reached coverage in 10.069 seconds with 26 hits and no misses.
This test now sends simulated reports through the same decoder as the
GameInput reader.

The decoder also keeps the raw whammy and tilt values and separate masks
for upper and solo frets. Fixtures verify whammy at 0, 128 and 255, tilt
at 0, 208 and 255, all five solo frets individually, and an upper/solo
chord with unrelated bits masked out. The existing five-fret player uses
the union of both fret banks. Whammy and tilt decoding have been verified
with synthetic payloads; gameplay effects and hardware calibration remain
unverified.

### Interactive whammy and tilt

The Stratocaster whammy byte controls the depth of a smoothed,
variable-delay pitch modulation on the guitar stem. Audio block lengths
and the completed-frame gameplay clock are preserved. The tilt byte
activates an experimental four-second double-score effect at 208 and
rearms below 176. Holding the guitar tilted produces one activation.

In Só Os Loucos Sabem on Hard, simulated GIP reports arrived at the first
guitar chord. The run hit 26 notes/chords with zero misses, submitted
196,202 audio frames with modified guitar samples, and awarded 1,825
bonus points after one tilt activation. The tilt effect does not
implement the authored Overdrive meter or phrase rules.

### Authored Overdrive

The five-fret importer uses MIDI note 116 on the selected instrument
track to find phrase boundaries. The highway marks phrase notes, and the
session earns 25% meter for each phrase with every chord hit. A new tilt
requires at least 50% meter. While active, the boost doubles judgement
points and drains along the song tempo at a rate of one full meter per
32 quarter notes. Whammy also modulates the guitar stem during playback.

On the Hard chart of Só Os Loucos Sabem, the runtime found 12 authored
phrases. Simulated GIP input was denied at empty meter, earned two
phrases, activated once, received 3,800 bonus points, and played until
the active meter emptied. The session recorded 164 hits and no misses.

### Whammy during Overdrive sustains

Holding the whammy bar during a hit sustain in an authored Overdrive
phrase adds energy while the matching frets stay held. Gain follows
song tempo and is capped by the meter. This also applies while
Overdrive is active.

A Release run of Só Os Loucos Sabem on Hard with simulated Stratocaster
reports recorded 181 hits and zero misses in 49.515 seconds. Whammy
earned 22.75 percentage points of meter. The run earned two phrases,
denied one early tilt, activated once, awarded 5,425 bonus points, and
ended after the active meter drained. Both strum directions hit on all
five frets. Physical Stratocaster behavior remains unverified.

### Whammy energy from Overdrive sustains

A held whammy earns one thirty-second of a full meter per quarter note
during a successfully hit Overdrive sustain. The session clips the
interval at the sustain end. Releasing the fret ends the sustain for
energy purposes, and releasing the whammy halts the gain until it is
pressed again. The meter caps at 100%. Synthetic tests cover these
boundaries and reject energy gain for notes outside a phrase.

On the Hard chart of Só Os Loucos Sabem, simulated GIP input earned an
extra 0.227494 of a full meter through whammy, completed two authored
phrases, activated by tilt once, and reached zero energy after the boost.

### Guitar solo sections

The five-fret importer maps MIDI note 103 on the selected guitar track
to solo sections. The highway marks their notes in cyan. During a solo,
a new lower-fret press can hit the matching note or chord in the regular
timing window without a strum. Outside the section, the normal strum
rule applies. Holding a lower fret cannot hit repeated notes by itself.

The previous Hard test of Só Os Loucos Sabem earned 22.7494 percentage
points of Overdrive from whammy, with 181 hits and zero misses
(stratocaster-whammy-energy-09931c.log). The MIDI has no authored solo
markers, so the solo test used the first 32 chords as a temporary solo
in memory. Simulated GIP packets hit all 32 without strumming and
covered all five lower frets (0x1f). The run recorded 181 total hits,
zero misses, and continued to earn Overdrive through whammy
(stratocaster-solo-a03736.log).

### Solo accuracy bonus

The earlier in-memory GIP test hit 32 of 32 solo notes or chords without
a strum across all five lower frets (stratocaster-solo-a03736.log).
The session now counts each chord once and awards a bonus when all
chords in the section have been judged. RB4PC awards zero at 50% or
less, scales linearly above 50%, and awards 100 points per chord at
100%. It adds the bonus once to the session score, independently of
Overdrive. Tests cover 100%, 75%, and 50%.

The test copy of Só Os Loucos Sabem contains MIDI note 103 on PART GUITAR
from tick 1536 through tick 3792 (exclusive). On Hard, it imported one
MIDI-defined solo without the in-memory fallback. Simulated GIP reports
hit 32/32 without strumming across all five lower frets and earned
3,200 solo bonus points. The run recorded 181 hits, zero misses and
26,000 points (solo-marker-aec842/gameinput-solo.log). The original MIDI
retained the SHA-256 recorded in its assembly manifest.

The marked Hard fixture also passed two partial GIP runs. The player
left the first eight solo chords untouched for 24/32 (75%) and earned
1,600 bonus points. It left the first 16 untouched for 16/32 (50%) and
earned zero bonus points. Both runs stopped when the marked section
was scored, and all recorded hits in it were lower-fret taps without
strumming (solo-marker-aec842/gameinput-solo-75.log and
solo-marker-aec842/gameinput-solo-50.log).

The solo HUD shows hits divided by judged chords while the section is
in progress. Pending chords do not affect the live percentage. Once
the section is judged, the HUD displays the final percentage and bonus.
The marked Hard fixture produced 320 live HUD frames in each simulated
run, followed by 24/32 (75%, +1,600) and 16/32 (50%, +0) respectively.
The partial-run simulator holds the result on screen for two seconds
before closing (gameinput-solo-hud-75.log and gameinput-solo-hud-50.log).

### Hammer-ons and pull-offs

Hard and Expert mark eligible single notes using the native writer
timing convention (strictly less than 170 ticks at 480 PPQN, scaled
to the MIDI resolution). Force markers can override automatic
classification, with forced strumming taking precedence. Outside solos,
a fret change can hit a HOPO only after the immediately preceding note
or chord was hit. Releasing a higher fret reveals an already-held lower
fret for a pull-off. The ordinary timing window still applies.

The marked Só Os Loucos Sabem fixture has no ascending HOPO transition
on Hard outside the solo. Simulated GIP reports exercised a fresh fret
press on an eligible note and a release of a higher fret over a held
lower target. The run recorded 1 hammer-on, 15 pull-offs, 32 solo taps,
181 total hits and 0 misses (gameinput-hopo-89b53c.log). A separate
automated test covered an ascending hammer-on with the lower fret held.

The same marked fixture contains one ascending HOPO outside the solo on
Expert. The targeted GIP simulation held green and pressed red without
strumming at MIDI tick 63744 (207.573 seconds). The run confirmed the
ascending hit, with 2 hammer-ons including that hit, 90 pull-offs,
32 solo taps, 840 total hits and zero misses
(solo-marker-aec842/gameinput-hopo-expert-afc655.log).

### Sustain scoring

The Expert ascending hammer-on was verified at tick 63744: the simulated
Stratocaster kept green held and pressed red without strumming. The
session logged 840 hits, zero misses, two hammer-ons and 90 pull-offs
(solo-marker-aec842/gameinput-hopo-expert-afc655.log).

An accepted sustain now scores 25 points per quarter note per held fret
in RB4PC. Chord lanes use their own MIDI end times. Release ends scoring
for that lane, and pressing it again does not restore the old sustain.
The total also includes the existing Overdrive bonus when applicable.

The same marked Expert chart has long sustains in chords. In the GIP
release test, the simulator hit the chord at tick 1584 and kept one
lane pressed. The fret was released at 5.376 s, ahead of its scheduled
end at 5.5365 s. That fret had earned four sustain points at release
and still had four at the scheduled end
(solo-marker-aec842/gameinput-sustain-release-551122.log).

### Hit streak and score multiplier

The next hit scores 2x, 3x, or 4x after 10, 20, or 30 consecutive
hits, respectively. A missed note resets the streak to zero and the
base multiplier to 1x. Sustain points use the current streak multiplier
as they accrue. Overdrive doubles note and sustain points after the
streak multiplier is applied.

The marked Expert fixture reached 4x and scored at 8x during Overdrive
using simulated GIP packets. It accrued 5,466 sustain points while the
streak multiplier was above 1x, then reset to 1x after one intentional
miss (solo-marker-aec842/gameinput-multiplier-49d56a.log).

The multiplier fixture registered 126 hits, one intentional miss, and
52,004 total points. It recorded peak 4x, combined Overdrive 8x,
5,466 sustain points during a streak, and a return to 1x
(solo-marker-aec842/gameinput-multiplier-49d56a.log).

### Post-song stars

The result screen shows zero to five stars when audio playback finishes.
RB4PC uses thresholds of 20%, 40%, 80%, 160% and 280% of the chart's
reference score. This reference assumes 100 points per chord plus
full sustain points at 1x. The result uses the actual score, including
streak, solo and Overdrive bonuses. Abandoned and partial diagnostic
runs do not receive a final rating.

A full simulated GIP run of the marked Expert chart reached the result
screen after 213.79 seconds. It recorded 841/841 hits, 386,896 points,
a 95,245-point reference and 5/5 stars
(solo-marker-aec842/gameinput-stars-expert-ca92f1.log).

The same Expert fixture also completed playback with neutral GIP
reports after a fixed opening sequence. With 230 hits and 611 intentional
misses it scored 122,259 for 3/5 stars. With 430 hits and 411 intentional
misses it scored 210,655 for 4/5 stars. Both used the same 95,245-point
reference as the 5/5 baseline (841 hits, 386,896 points).
Reports: gameinput-stars-expert-3-partial.log and
gameinput-stars-expert-4-partial.log in solo-marker-aec842.

### Gold stars on Expert

The post-song screen awards gold stars on Expert at 380% of the
reference score. Gold uses the existing five icons with a distinct
color and label. The ordinary 3/5 and 4/5 results above scored 122,259
and 210,655 with the same 95,245-point reference.

The marked Expert fixture requires 361,931 points for gold. A full
simulated GIP round finished with 386,023 points and 841/841 hits,
earning five gold stars (solo-marker-aec842/gameinput-gold-stars-expert.log).
The threshold and its Expert-only restriction are covered by automated
tests.

On the same Expert fixture, a GIP run that omitted the final 191 chords
ended with 650 hits and 302,833 points. It earned regular 5/5 stars
with Gold stars: no (gameinput-five-stars-no-gold.log). This chart
awards regular five stars from 266,686 through 361,930 points.
The gold run above scored 386,023 and exceeded the 361,931-point cut.

The regular five-star Expert run scored 302,833 with 650 hits and 191
misses. Two additional full runs used the same verified GIP input path
and marked MIDI. With 85 hits and 756 intentional misses the runtime
awarded 1/5 stars at 32,285 points (gameinput-stars-expert-1-retry.log).
With 120 hits and 721 intentional misses it awarded 2/5 stars at
48,979 points (gameinput-stars-expert-2-partial.log). An initial
below-threshold run scored 18,066 and correctly received 0/5 stars
(gameinput-stars-expert-1-partial.log). All used the 95,245-point reference.

The 1/5 and 2/5 results are confirmed by the completed Expert runs
at 32,285 and 48,979 points, respectively. A separate full run with
neutral simulated GIP reports throughout reached 213.79 seconds
with zero hits, 841 misses, zero score, and 0/5 stars. It used the same
marked MIDI and 95,245-point reference (gameinput-stars-expert-zero-hits.log).

### Performance meter and song failure

The earlier zero-hit Expert rating test finished the entire chart with no
hits, 841 misses, a score of zero, and 0/5 stars
(gameinput-stars-expert-zero-hits.log).

The performance meter starts at 50%. Hits recover two percentage points
up to 100%, and misses cost five. In normal play, reaching zero stops
gameplay and audio and shows SONG FAILED instead of a star rating.
Score-range and solo diagnostics can continue at zero for reproducibility.

On the same marked Expert chart, the failure test used neutral simulated
GIP packets. After ten misses the meter reached 0% at 7.040 seconds.
The result recorded Failed: yes, Cancelled: no, score zero and no star
rating (gameinput-performance-failure-expert.log).

The follow-up Expert recovery test kept failure enabled. Neutral GIP
reports missed the first six chords, dropping performance from 50% to
20%. Five subsequent GIP hits raised performance to 30% at 7.083 seconds
with no failure (gameinput-performance-recovery-expert.log). The earlier
neutral-only run failed at 0% after ten misses at 7.040 seconds
(gameinput-performance-failure-expert.log).

### No Fail mode

Set `no_fail=true` in the runtime launcher's `rb4pc.ini`, or append
`--no-fail` to the standalone song player's command. The default is off,
including for older INI files that omit the setting. The performance meter
still drops to zero and can recover on hits while No Fail is active.

On the same solo-marked Expert copy of Só Os Loucos Sabem, both runs used
neutral simulated GIP reports. With the default setting, the tenth miss
at 7.040 seconds caused failure at 0%
(gameinput-performance-failure-control-expert.log). With No Fail enabled,
the meter stayed at 0% while play continued through five more misses. The
harness stopped at 8.299 seconds with 15 misses, no failure, and no
cancellation (gameinput-performance-no-fail-expert.log).

The full-length follow-up used the same Expert chart and simulated GIP
input with zero planned hits and No Fail enabled (`--simulate-hit-limit=0 --no-fail`). Playback
ended normally at 213.790 seconds. The result recorded 0 hits, 841 misses,
a score of 0, 0% performance, 0/5 stars, no failure, and no cancellation
(gameinput-performance-no-fail-full-expert.log). The hit-limit diagnostic
also permits play at zero performance on its own. The paired short runs
above isolate the effect of the No Fail setting.

The isolated Expert test used `--simulate-neutral-song` on the same chart. It sends neutral
GIP packets for the entire song and keeps failure enabled by default.
The control run failed on its tenth miss at 7.040 seconds without a
star rating (gameinput-neutral-song-control-expert.log). Adding `--no-fail`
was the only change in the second run. It finished playback at 213.790
seconds with 0 hits, 841 misses, a score of 0, 0% performance, and 0/5
stars, without failure or cancellation
(gameinput-neutral-song-no-fail-expert.log).

The No Fail recovery run used `--simulate-recovery --no-fail` on the same Expert chart. Ten
misses brought the performance meter from 50% to 0%. Five subsequent
GIP solo taps raised it to 10%. The harness stopped at 8.192 seconds
after the fifth hit, with no failure or cancellation
(gameinput-performance-recovery-no-fail-expert.log).

The extended No Fail recovery run on the same Expert chart let the first
ten notes pass, reaching 0% performance. Fifty consecutive hits from
simulated GIP packets restored the meter to 100% at 18.688 seconds. The
harness ended at the fiftieth hit without failure or cancellation
(gameinput-performance-full-recovery-no-fail-expert.log).

The full-song recovery run used `--simulate-recovery-full-song --no-fail` on the same Expert chart.
Simulated GIP packets left the first ten notes untouched and hit all
831 remaining notes (98.81% overall). The meter reached a minimum of 0%
and ended at 100%. Playback finished at 213.790 seconds with 381,032
points and five gold stars, without failure or cancellation
(gameinput-recovery-through-song-no-fail-expert.log).

The repeated-recovery run used `--simulate-repeated-recovery --no-fail` on the same Expert chart.
Simulated GIP input skipped notes 1–10 and 101–120, hitting all other
notes. The meter recovered from 0% to 100% twice and finished at 100%.
The run ended normally at 213.790 seconds with 811 hits, 30 misses,
365,402 points, and five gold stars
(gameinput-repeated-recovery-no-fail-expert.log).

The follow-up used `--simulate-recovery-then-misses --no-fail` on the same Expert chart. It missed notes
1–10, hit notes 11–100, then left every note from 101 onward untouched.
After one recovery to 100%, the meter fell to 0% again and stayed
there through the end of playback at 213.790 seconds. The run finished
with 90 hits, 751 misses, 33,354 points, and one star, without failure
or cancellation (gameinput-recovery-then-misses-no-fail-expert.log).

The partial second recovery run used `--simulate-partial-second-recovery --no-fail` on the same Expert chart.
It repeated the one-star run through note 120, then hit notes 121–150
with simulated GIP input and left the rest untouched. The 30 additional
hits raised the second recovery to 60%. The meter returned to 0%
before playback ended at 213.790 seconds. The run finished with 120
hits, 721 misses, 39,848 points, and two stars, without failure or
cancellation (gameinput-partial-second-recovery-no-fail-expert.log).

The extended second recovery run used `--simulate-extended-second-recovery --no-fail` on the same Expert chart.
It repeated the two-star run through note 150, added 100 simulated GIP
hits on notes 151–250, and left the rest untouched. The performance
meter recovered from 0% to 100% twice and finished at 0%. Playback ended
normally at 213.790 seconds with 220 hits, 621 misses, 111,654 points,
and three stars (gameinput-extended-second-recovery-no-fail-expert.log).

The four-star run used `--simulate-four-star-recovery --no-fail` on the same Expert chart. It matched the
three-star run through note 250, hit 130 more notes (251–380), and left
all later notes untouched. The meter recovered from 0% to 100% twice
and finished at 0%. Playback ended normally at 213.790 seconds with
350 hits, 491 misses, 168,040 points, and four stars
(gameinput-four-star-recovery-no-fail-expert.log).

The five-star run used `--simulate-five-star-recovery --no-fail` on the same Expert chart. It matched the
four-star run through note 380, hit 300 more notes (381–680), and left
all later notes untouched. The meter recovered from 0% to 100% twice
and finished at 0%. Playback ended normally at 213.790 seconds with
650 hits, 191 misses, 295,130 points, and five regular stars
(gameinput-five-star-recovery-no-fail-expert.log).

The gold-star rerun used `--simulate-repeated-recovery --no-fail` on the same Expert chart. It matched the
regular five-star run through note 680, then hit all 161 remaining notes
with simulated GIP input. The meter recovered from 0% to 100% twice and
finished at 100%. Playback ended normally at 213.790 seconds with 811 hits,
30 misses, and 366,093 points, above the 361,931-point gold cutoff.
The regular five-star run scored 295,130 points with 650 hits
(gameinput-gold-star-recovery-no-fail-expert.log).

The failure-enabled control used the same two-drop Expert GIP script as
the five-gold-star, 366,093-point run above, with No Fail disabled.
The tenth consecutive miss brought the meter to 0% at 7.040 seconds and
ended the session immediately. The result recorded failure, zero hits,
zero recoveries, and no star rating or cancellation
(gameinput-repeated-recovery-failure-enabled-expert.log).

With failure still enabled, the follow-up used `--simulate-failure-after-recovery` on the same Expert
chart. The first six misses dropped performance from 50% to 20%.
Simulated GIP input hit notes 7–100 and the meter reached 100%.
Twenty more misses (notes 101–120) brought it to 0% and caused failure
at 34.091 seconds. The result recorded 94 hits, 26 misses, 36,111 points,
no star rating, and no cancellation (gameinput-failure-after-recovery-expert.log).

The paired No Fail run used `--simulate-failure-after-recovery --no-fail` on the same Expert chart. It repeated
the six initial misses, hit notes 7–100, and missed notes 101–120. After
the meter dropped from 100% to 0%, simulated GIP input hit all 721
remaining notes and restored the meter to 100%. Playback ended normally
at 213.790 seconds with 815 hits, 26 misses, 368,911 points, and five
gold stars (gameinput-six-misses-second-recovery-no-fail-expert.log).

The next two Expert runs reused the 368,911-point gold-star sequence
with No Fail and simulated GIP. Adding misses on notes 401–420 produced
a third sequence of misses and a second actual zero, since the six
initial misses only dropped the meter to 20%. The run finished at 100%
with 795 hits, 46 misses, 353,852 points, and five regular stars
(gameinput-third-drop-no-fail-expert.log).

Adding misses on notes 601–620 to the same sequence produced three
actual drops to 0%, each followed by recovery to 100%. Playback
finished normally at 213.790 seconds with 775 hits, 66 misses, 339,588
points, and five regular stars (gameinput-three-zeroes-no-fail-expert.log).

The alternate Expert sequence used `--simulate-close-zeroes --no-fail`. Simulated
GIP input missed notes 1–10, 12, and 14. The first ten misses brought
the meter to 0%. Notes 11 and 13 each raised it to 2% before the
next miss returned it to 0%. The log counted three entries into 0%
and one full recovery to 100%. Playback finished at 213.790 seconds
without failure or cancellation, with 829 hits, 12 misses, 380,015
points, and five gold stars (gameinput-close-zeroes-no-fail-expert.log).
The prior three-full-recovery run recorded five regular stars at
339,588 points. The gold cutoff was 361,931 in both runs.

The full-recovery gold run used `--simulate-full-recovery-gold --no-fail` on the same Expert chart.
Simulated GIP input missed notes 1–10, 327–346, and 563–582,
then hit every other note. It also activated Overdrive four times
using earned energy. The meter reached 0% three times and recovered
to 100% after each drop. Playback finished normally at 213.790 seconds
with 791 hits, 50 misses, 454,417 points, and five gold stars
(gameinput-full-recovery-gold-no-fail-expert.log). The earlier alternate
run reached 0% three times and scored 380,015 points with one full
recovery, also earning five gold stars.

The paired run used `--simulate-full-recovery-no-overdrive --no-fail` with the same 50 misses and no
simulated tilt activation. The meter dropped to 0% three times and
returned to 100% after each drop. The run finished normally at 213.790
seconds with 791 hits, zero Overdrive activations, and 327,936 points.
That earned five regular stars, 33,995 points below the 361,931-point
gold cutoff. The four-activation run above earned five gold stars with
454,417 points (gameinput-full-recovery-no-overdrive-no-fail-expert.log
records the zero-activation run).

The one-activation run used `--simulate-full-recovery-one-overdrive --no-fail` with the same
50 misses. It recovered from 0% to 100% three times and finished
normally at 213.790 seconds with 791 hits and 367,855 points. One
Overdrive activation was enough for five gold stars, 5,924 points
above the cutoff. The zero-activation run scored 327,936 and earned
five regular stars (gameinput-full-recovery-one-overdrive-no-fail-expert.log
records the one-activation run).

The late-activation run used `--simulate-full-recovery-late-overdrive --no-fail` with the same
50 misses and three full recoveries. The simulator delayed its only
successful Overdrive activation until note 650 at 162.389 seconds.
The song ended normally with 791 hits, 388,715 points, and five gold
stars, 26,784 points above the gold cutoff and 20,860 above the earlier
single-activation run (gameinput-full-recovery-late-overdrive-no-fail-expert.log).

### Simulated test coverage

The recorded Expert runs cover failure on the first drop to zero and
after a recovery, continued play at zero with No Fail, completion with
zero through five regular stars, and Expert gold. With the same 50
misses and three full recoveries, zero Overdrive activations yielded
327,936 points and five regular stars. One early activation yielded
367,855 and gold, one late activation yielded 388,715 and gold, and
four activations yielded 454,417 and gold.

The automated regression feeds decoded GIP packets through three
10/20/20-miss sequences and three 50-hit recoveries. It checks every
two-point gain, the zero and 100% boundaries, and the final rating.
The paired normal session stops after the tenth miss, even when
subsequent hits are sent. The full Release CTest suite passed all
three targets. Physical Stratocaster input and device reconnection
are outside the simulated coverage.

### Physical Stratocaster validation

The Windows preflight reported zero connected GameInput devices and no
connected XInput controllers. A two-second capture returned no
physical Stratocaster reports, so hardware validation remains pending.

With the guitar paired before launch, use `rb4pc-input-probe --watch-stratocaster 60` to capture
changes in both fret banks, strum buttons, whammy, and tilt through the
same GameInput decoder used during a song. During interactive play,
verify both strum directions, fret and solo inputs, whammy, tilt, and
input after a disconnect and reconnect. The runtime currently enumerates
once at startup and retains the selected device. If the receiver presents a
new device object on reconnect, the current runtime has no rediscovery path.

### Launcher validation without an instrument

The catalog scan accepted one copied So Os Loucos Sabem session after
verifying its chart, MOGG, and mix metadata hashes. The graphical library
displayed the entry and opened gameplay when selected. The launcher's
direct selection command, `rb4pc-launcher <songs-directory> --play <short-name>`, uses the same verified catalog,
configuration, and gameplay entry point. An unknown short name was
rejected before gameplay.

Two direct runs used isolated INI files with muted master volume and no
instrument input. With No Fail off, the session failed on the tenth miss
and had no rating. With No Fail on, the audio-clocked session completed
with 841 misses, zero hits and points, and zero stars. Neither run was
cancelled. The standalone song player also completed the same verified
directory with neutral simulated GIP reports in 213.790 seconds and
produced zero stars. All three Release CTest targets passed.

Local evidence is under build/launcher-smoke-216aa54a in false/direct.log,
true/direct.log, and verified-directory-full.log. Physical Stratocaster
input and reconnection during gameplay remain pending.

### Interactive launcher match cycle

The launcher keeps the catalog, difficulty selector, guitar highway,
and result screen in the same window. Arrow keys and the D-pad select;
Enter or A confirms. Results show the song, difficulty, score, hits,
and stars when rated. Enter or A replays the same song and difficulty.
Escape or B returns to the catalog and preserves the selected song.
The direct command still plays one round and defaults to Expert.

In one launcher process, the keyboard selected So Os Loucos Sabem
from the second row, started Expert, replayed Expert from the failure
screen, then returned to the catalog with the second row selected.
The same window then ran Easy and returned to the same catalog selection.
All three intentional no-input attempts failed after ten misses
(build/launcher-cycle-000ac407/single-window.log).

A separate short synthetic chart with three notes and silent audio
completed on Expert and Easy in one launcher window. Both runs displayed
zero stars and zero of three hits on the result screen
(build/launcher-cycle-000ac407/completion/completion.log).
All three Release CTest targets passed.

### Local records and pause menu

The launcher stores personal bests in the records directory next to
rb4pc.ini, keyed by song short name and difficulty. A rated finish
stores score, hits, misses, and stars when it beats the existing score
or establishes the first record. The difficulty selector shows each
record, and the results screen highlights a new personal best. Lower
or equal scores, failures, and cancellations preserve the prior result.

Press P or Escape during launcher gameplay, or Menu on a controller,
to open the pause menu. It offers Resume, Restart Song, and Song Library.
The pause stops the waveOut transport and freezes the gameplay position;
resuming continues on the same audio-frame clock. Restart and catalog
exit cancel the current attempt without submitting a record.

Keyboard validation used a muted, 24-second synthetic fixture. The
position stayed at two seconds during a 36-second pause. Resume
continued to a rated finish, and an earlier attempt verified restart
and catalog return in the same window. A separate short fixture
established a first record at zero points, improved it to 589 with
simulated GIP, and preserved 589 after another zero-point finish.
The launcher showed the new-record notice and the stored score.
Evidence is in build/records-keyboard-496db0c0.

The two-song catalog was verified and the complete simulated GIP runs
saved 116,666 points and five regular stars on So Os Loucos Sabem Easy,
382,861 and five gold stars on its Expert chart, and 274,076 and five
gold stars on abcdefu Expert. A new launcher process displayed all three
records in their respective song and difficulty rows.
Evidence is in build/records-validation-ce330838.
All three Release CTest targets passed, including regression assertions
for persistence, isolation, improved scores, and rejection of invalid
attempts. Physical Stratocaster tests remain pending.

### Launcher latency calibration

From the song library, C opens latency calibration. M starts ten sound
clicks timed by the Windows audio playback cursor. Press Space on the
clicks. The median of at least four distinct beats is inverted to obtain
the gameplay adjustment because the runtime adds that value to the
audio clock. T checks timing with the draft correction, the arrows
adjust it in 10 ms steps, R previews zero, Enter saves, and Escape
leaves the screen. The launcher preserves master volume and No Fail
when saving the adjustment in the local rb4pc.ini.

The keyboard check opened the screen, captured Space input during
measurement and test playback, showed a residual timing error, changed
the draft value with the arrows, and saved it with Enter. Injecting a
140 ms delay into simulated GIP strums produced a -140 ms estimate.
With the same delay and the three-note runtime_check chart, the
uncalibrated run hit 0/3 notes. After saving -140 ms and starting a
fresh launcher process, it hit 3/3. Both used the same verified song
directory and the same No Fail setting. Evidence is in
build/calibration-validation-8221c85a. The automated tests also cover
under-sampling, duplicate beats, outliers, and both correction signs.
All three Release CTest targets passed.

### Practice, keyboard settings, mixer, and Quickplay queue

From the difficulty selector, T opens Practice. Choose the start and
end in seconds and the speed with the arrow keys, then press Enter.
Each pass seeks to the same source audio frame, clips notes and
sustains at the selected boundaries, and uses a fresh gameplay session.
Current and previous hits and misses are displayed separately. Practice
continues at zero performance and never submits a record. Use the pause
menu to go back to the library. The cue restarts playback between
passes. Reduced speed changes pitch along with tempo.

Keyboard validation on So Os Loucos Sabem Expert displayed four passes
of 0–15 seconds at 75%, including a pause and resume. Simulated GIP
practice from 5–9 seconds hit 19 of 19 notes on three consecutive
passes at each speed. Completed audio time between the first and last
buffer callbacks was about 3.95, 5.27, and 7.89 seconds at 100%, 75%,
and 50%, respectively. Logs are in build/practice-validation-d6588246.

From the library, K opens keyboard controls. Select an action with the
arrows, press Enter, and press its new key. S saves the five fret keys,
both strum directions, and pause in the INI. The test saved H for
pause and used it during Practice. M from the difficulty selector opens
the stereo mixer for the selected song's metadata stems. Select a row,
adjust in 5% steps with Left/Right, and press Enter to save. The test
saved guitar at 95% and left the vocal and other stems at 100%; the
master was muted for the run. The automated mix test verifies that a
guitar adjustment leaves the other channel at its expected master gain.

Press Q at the difficulty selector to add a song and difficulty, or Q
in the library to view the queue. Enter starts the queue and advances
from each result. The real keyboard test ran So Os Loucos Sabem Expert
and abcdefu Hard in order and returned to the library from result 2/2.
Both were left to fail intentionally. A separate queue of two short
fixtures completed at Expert and Easy and saved both rated results
under their own song and difficulty (build/queue-validation-2c9d3ca3).

All three Release CTest targets passed. Physical Stratocaster input
and reconnection are still pending.

### Practice audio, instrument selection, and launcher regression

Practice prepares the selected chart and stereo audio once per session. It
keeps the native sample rate at 50%, 75%, and 100%. The shorter playback
rates use overlap-add time stretching. The audio clock maps back to the
source chart at every speed. Each loop starts a fresh score in the same
window. Practice uses the mix levels selected before the session. Live
whammy and miss attenuation are applied during regular songs.

At the difficulty screen, press I to switch between Guitar and Bass when
both charts exist. Difficulty labels indicate which charts are available.
Quickplay remembers the instrument for each queued entry. Guitar records
remain at the existing song and difficulty path. Bass records live in its
bass subdirectory. Results show hit percentage, longest streak, solo
hits and bonus when present, and score difference from the previous best.

In the catalog, press F to filter by short name, title, or artist. Use
Enter to finish the search or Esc while editing to clear it. O cycles
between file name, title, and artist, while keeping the same selected
song when it remains visible. Packages with a readable song.ini show
its title and artist. The catalog also marks available Guitar and Bass
charts based on the MIDI.

For the automated launcher regression, launch the executable from a fresh
working directory with a Windows audio device available:

```text
rb4pc-launcher.exe <songs-dir> --validate-journey <guitar-song> <bass-song>
```

Use exact package short names with Expert charts. The guitar package needs
notes between 5 and 9 seconds. Both arguments may name one package with
both charts. The probe checks catalog filtering and selection, saves and
reloads an 85 ms GIP calibration, completes two 75% Practice loops, then
reuses the Quickplay queue playback and record-writing path for Guitar and
Bass. It exits with an error on a missed note, missing result, or
incorrect persisted record.

The 440 Hz test checks pitch, output duration, and stereo phase at all
three speeds. The original 5–9 second Expert clip of Só Os Loucos Sabem
had 19 hits and no misses on each of nine simulated GIP attempts. The
Expert Bass session on abcdefu recorded 144 hits, no misses, 68,419
points, and five stars. A separate 10-second synthetic package provided
both instruments for the automated journey and verified different local
records for the same song and difficulty.

### Device clock, drum pads, and local guitar and bass

The streaming player reads WinMM's current sample position. It clamps that
position to the frames already submitted and uses completed buffers if the
device cannot report a position. Practice maps the same hardware clock to
the original chart timeline at its selected speed. Launcher output records
the source duration, observed wall playback time, and largest source-time
advance seen between audio callbacks. The advance measures callback
granularity. It does not measure speaker-to-display latency.

The `--probe-practice-pause` switch opens the existing pause menu in the
first simulated Practice attempt and checks that the reported clock holds
before resuming. The 5–9 second Expert clip of Só Os Loucos Sabem passed
that check at 50%, 75%, and 100%, with 19 hits and zero misses on all nine
attempts.

Press I in the difficulty selector to cycle through the charted
instruments. Drums use the first five configured keyboard keys in
kick, red, yellow, blue, and green order. The defaults are 1 through 5.
Pad strikes have no strum requirement. A multi-pad note accepts its
pads together or within 50 ms. Holding a pad does not trigger repeated
strikes. Drum scores live in the difficulty's drums record subdirectory.
The current mode reads the five standard lanes in PART DRUMS.

Press D when the selected difficulty has both Guitar and Bass charts.
The left player uses the keyboard and the right player uses the
controller. Both tracks use the same audio clock, with separate hit
counts, scores, stars, and performance meters. Either player can keep
playing when the other meter reaches zero. Local duo results are shown
together in the launcher.

For compatibility diagnostics, run:

```text
rb4pc-launcher.exe <songs-dir> --inspect-catalog
```

This reports the available difficulties for each chart or the reason a
package or MIDI cannot be consumed. Local test packages included a
tempo change with Expert-only Guitar and Drums, Expert-only Bass, and
a hash-verified file with a malformed MIDI header.

For the long-session regression, run from a fresh working directory:

```text
rb4pc-launcher.exe <songs-dir> --validate-long-session <guitar-song> <bass-song>
```

The regression confirms the audio position holds while paused, selects
restart and return-to-library through the pause menu, completes an
Expert guitar and bass queue with GIP simulated, and reopens the window
and the settings and records on disk.

The complete real-song queue passed with 841 guitar hits in Só Os
Loucos Sabem and 144 bass hits in abcdefu, with zero misses in both.
The observed wall durations differed from the source durations by about
6 ms and 49 ms respectively. The saved calibration was -85 ms. The
Expert abcdefu drum run had 379 hits, zero misses, and five stars. A
synthetic drum chart also saved separate Easy and Expert records. The
duo fixture produced 14 hits per player, and a second run left the
guitar idle with zero hits while Bass again hit all 14 notes.

### Vocals, pro drum lanes, live band and recovery

Press V in the catalog to open the vocal mode for a song with a pitched
PART VOCALS track. The mode uses the default Windows microphone and shows
the current phrase, lyric, and detected pitch. The synthetic four-note
phrase scored 400 points and four hits in tune, zero with every note
three semitones sharp, and zero in silence. The microphone backend has
not been tested with a physical microphone in this validation.

For authored pro drum charts, yellow, blue and green notes outside the
corresponding tom markers are cymbals. White caps on the highway mark
cymbal notes. In solo drums, keys 6–8 strike the three cymbals. Standard
charts with no tom markers retain their five-pad controls.

Press B on the difficulty screen for songs with all four charts.
Select the difficulty per player in the band setup with Up/Down and
Left/Right. Guitar uses the configured keyboard bindings, bass uses the
controller, drums use numpad 0–4 for kick and pads and numpad 5–7 for
cymbals, and vocals use the default microphone. Band results include
individual scores and the total. The automated fixture played Guitar
Expert, Bass Hard, Drums Medium, and Vocals Easy, with 4, 4, 5 and 4 hits
respectively and zero misses.

During Quickplay, F5–F8 step the gain of guitar, bass, drums, and
vocals through 100%, 75%, 50%, 25%, and 0%. This setting lasts for the
current attempt. Band miss attenuation is applied to the affected stem
independently, and the effect depends on the package having that stem.
A four-channel test verifies bass attenuation while leaving the other
three gains unchanged.

A detected controller disconnect pauses audio and offers resume after
reconnection or a return to the catalog. If the audio output fails,
the launcher offers to restart the song from the beginning or return
to the catalog. The simulated fault test verifies that the audio clock
holds during controller loss and that an audio failure does not save a
partial record.

```text
rb4pc-launcher.exe <songs-dir> --play <song> --difficulty EXPERT --simulate-band HARD MEDIUM EASY
rb4pc-launcher.exe <songs-dir> --play <song> --probe-recovery
```

### Full-song vocal audit, practice selection, and audio recovery

Use `rb4pc-launcher.exe <songs-dir> --audit-vocals <short-name>` to compare
every MIDI vocal phrase with pitch estimates from the isolated MOGG
vocal channels. The CSV reports MIDI bounds, first and last detections
within each phrase, and raw and adjusted match counts. The decoder uses
50 ms windows. Estimates are grouped by overlapping windows, so the
detection bounds are approximate and may extend beyond a MIDI boundary.
The summary also searches small timing shifts for the best score.
It leaves the audio, MIDI, and saved calibration untouched.

For abcdefu, channels 6 and 7 yielded pitched observations in all 42
phrases across the 176.865-second file. The unshifted run matched 234
of 522 pitched notes at the gameplay threshold. A candidate shift of
-30 ms raised that count to 254. The audit demonstrates coverage; it
does not establish that all charted pitches match the recording.

For guitar, bass, and drums, use T in the difficulty selector. Press R
in Practice setup to cycle through MIDI sections where available. For
vocals, use T on a vocal song in the catalog and R to cycle through the
phrases. Solo drum gameplay uses the drum pad bindings from Player Inputs.
The two abcdefu loops at 50%, 75%, and 100% produced 9/14 vocal matches with
the isolated stem at 3–7 seconds and 6/6 drum hits at 40–44 seconds.

Press B at the difficulty selector for a song with two or more charted
instruments. In the band setup, Space enables or disables a part.
The guitar/drums, bass/vocals, and four-player formations were tested
with simulated inputs and all selected parts completed with zero misses.

Press P from the catalog for Player Inputs. Set offsets per player
or open the click calibration for the selected player with M. Select
the default or an enumerated microphone and use Space to rebind drum
pads. The screen flags shared guitar and drum keys. The settings
round-trip test checks independent offsets, microphone choice, and
pad keys. An instrument without an explicit offset inherits the global
guitar offset. Physical microphone capture and Stratocaster input
remain to be verified with hardware.

If Quickplay loses audio output, Enter starts a three-second countdown
and opens playback at the saved frame. R restarts the whole song and
Esc returns to the catalog. The regression injects a loss at six
seconds after gameplay has started, checks the audio position stays
fixed during the countdown, and completes the four-note chart with no
misses or duplicate judgements. An independent restart branch verifies
that an incomplete attempt leaves no record.

### Per-note vocal audit, phrase evaluation, and band recovery

Run `rb4pc-launcher.exe <songs-dir> --audit-vocal-notes <short-name>`
for one CSV row per authored note. Each row records its phrase, source
tick, MIDI bounds and target pitch, voiced and undetected duration,
out-of-tune duration, and the part of that duration in the first
or last 50 ms (at most one quarter of the note at each end).
Raw and timing-adjusted match percentages use the same scoring baseline.
The classifications describe the detector output. Undetected audio can
contain a voice or other sound that did not yield a stable pitch.

The abcdefu audit reproduced all 42 phrases and 522 notes. At zero
global offset it reported 234 hits, 227 misses dominated by low pitch
coverage, 40 misses dominated by off-target pitch away from note
edges, and 21 dominated by edge pitch errors. The same procedure
covered 417 notes across 26 phrases of Só Os Loucos Sabem, with
255 hits and no improvement from a global timing adjustment.

The solo vocal HUD shows whether pitch is on target, high, or low,
and displays the last phrase's time-weighted accuracy and hit count.
Speech-marked notes can score on signal activity. This uses an
energy gate and does not recognize lyrics or distinguish all noise
from speech. The synthetic partial phrase tested modulated pitch,
silence, and unpitched activity, producing 83.3% and two hits out
of three notes.

Player Inputs provides a separate positive vocal capture delay.
The synthetic probe estimated and saved 120 ms, then a fresh process
loaded it and restored the four-note reference phrase from 160 to
400 points. The probe uses a synthetic reference signal; measuring
the installed microphone still requires a physical capture test.

Practice keeps the original MIDI tick and note or chord identity
through every loop. Use `--practice-note-report` for per-note records
and a comparison between consecutive attempts. In the 5–9 second
Só Os Loucos Sabem test, the first attempt intentionally hit 12 of
19 notes. The second recovered all seven at 50%, 75%, and 100%,
with identical note positions at all three speeds.

The four-player band recovery probe interrupts playback twice while
Bass Overdrive is active. It compares the clock, score, streak,
judgements and Overdrive state before and after each countdown. All
four parts completed without misses after resuming.

### Detector comparison, adaptive Practice, and flexible Quickplay queue

Run `rb4pc-launcher.exe <songs-dir> --compare-vocal-detectors <short-name>`
to compare the original and current detectors at the same fixed MIDI
targets, zero time shift, 75-cent tolerance, and 65% note hit threshold.
The new detector accepts lower-energy input and uses a second-period
check before accepting weaker correlation peaks.

The full abcdefu stem changed from 234 to 263 hits out of 522, with 40
gains and 11 losses. Só Os Loucos Sabem changed from 255 to 264 out of
417, with 16 gains and seven losses. Both detectors produced zero hits
on the six silence, six noise, and six wrong-pitch controls. The new
detector hit all six quiet on-pitch controls. These are results for the
tested signals and chart alignment.

The vocal HUD joins syllables across a hyphen, suppresses the lyric
display for continuation tokens, and displays the moving target for a
charted slide. The front and end pitches are preserved when a Practice
clip cuts across a slide. Spoken notes retain the sound-activity gate.
A deterministic chart verified linked lyrics, a rising slide, and a
spoken marker with the existing note hit threshold.

Press Space on the Practice setup screen or use `--practice-adaptive`.
Adaptive Practice starts at 50% and requires two consecutive loops at
90% or better before each 25-point increase. The same original MIDI
identities are retained when the audio is prepared again. The 5–9
second Expert test of Só Os Loucos Sabem scored 12, 19, and 19 at 50%,
then 19 at 75%, with all original MIDI positions preserved.

Press B on a queue item to edit the lineup and individual difficulty.
Press B on the results screen to edit the next queued song, then
Enter to move on. Part choices belong to the queue entry; the player
input calibration remains in the launcher profile.

Use `--validate-flex-queue <first-song> <second-song>` with a fresh
working directory to run the synthetic queue regression. The two
packages must support the Guitar Expert, Bass Hard, Drums Medium,
and vocal parts used by the probe and have different audio formats.
The queue played two, four, and two instruments while switching
between 44.1 kHz stereo and 48 kHz four-channel audio. The middle
track injected interruptions within a sustain, at the vocal phrase
boundary, and near the end. Clock and gameplay snapshots were checked
during all three recoveries.

The final queue log recorded recoveries at source times 5.103, 7.005,
and 29.880 seconds. Every selected part finished with zero misses.
A separate isolated-vocal Practice test stayed at 50% through two
9/14 attempts, below the progression threshold.

### Vocal regression report, saved Practice, and library smoke checks

Run `rb4pc-launcher.exe <songs-dir> --audit-vocal-regressions <short-name>`
to compare the original, previous, and current detector at the fixed
MIDI target for each of the previously lost notes. The CSV includes
source tick, phrase, match percentages, and how much of the changed
detected pitch lies near an octave above or below the original estimate.
The same 75-cent tolerance and 65% score threshold are used throughout.

The detector now chooses a strong correlation peak before using a
weaker candidate. All 11 lost abcdefu notes and seven lost Só Os Loucos
Sabem notes recovered. Fourteen of the 18 had some detected pitch near
an octave above the original estimate. abcdefu moved from 263 to 273 and
Só Os Loucos Sabem from 264 to 267. Five improvements from the previous
detector were lost, while every previously hit original-baseline note
remained a hit. The silence, noise, and wrong-pitch controls returned
zero hits on the tested signals.

Vocal Practice displays the latest phrase's missed lyrics or MIDI ticks
with HIGH, LOW, or NO PITCH feedback. The labels reflect the largest
source of mismatch for the note. A controlled phrase tested one hit
and one of each miss category. In the abcdefu reference practice clip,
the report recorded ten hits and two HIGH and two LOW notes.

Practice markers and the latest attempt are saved under
`practice-history/<song>/<instrument>/<difficulty>.txt` in the profile
directory. Practice setup restores the interval and settings. The CLI
switch `--resume-practice` restores them in a fresh launcher process.
A simulated guitar attempt restored the 5–9 second interval at 75%
and improved from 12/19 to 19/19, with the seven recovered notes
matched by original tick and lane mask. Vocal history also restores
the previous note feedback.

On a Quickplay results screen, S skips the next queue entry. The
session summary lists completed, skipped, and incomplete entries,
restart counts, scores by player, and any new personal best. The
queue probe verified two completed entries with four hits each,
one skipped entry without a record, and one restart on the final entry.

Use `--validate-library` after the songs directory to check the required
files independently, decode audio, import Quickplay charts, and prepare
Practice clips. Use `--validate-library-launch` to also open Quickplay,
start playback, and return through the pause menu. The native abcdefu
Builder package and the assembled Só Os Loucos Sabem package passed.
A test copy with corrupt notes.mid and mix metadata failed with separate
diagnostics for both files and the session hash.

### Additional vocal stems, harmony selection, profiles, and queue checkpoints

The detector comparison retained 75 cents, a 65% note threshold, the
same MIDI target, and zero global shift. Three previously unaudited
local vocal stems improved without losing baseline hits:

| Song | Notes | Baseline hits | Current hits |
|---|---:|---:|---:|
| Sweet Child O' Mine | 459 | 121 | 165 |
| The Memory Remains | 508 | 66 | 100 |
| Beat It | 503 | 106 | 159 |

Each of the six silence, six noise, and six three-semitone-off pitch
controls scored zero hits. Beat It's isolated input was transcoded
from Opus to Vorbis for the local audit. Dyer's Eve and The Shortest
Straw were additional diagnostic cases with zero threshold hits in
both detectors. They should be checked against the source chart and
recording before using them to evaluate detector improvements.

Vocal Quickplay asks which available line to sing when a chart has
HARM1, HARM2, or HARM3. The direct launcher also accepts
`--vocal-part LEAD|HARM1|HARM2|HARM3` for vocals or band play. Synthetic
tests verified that four different notes authored at the same time
scored only for the chosen line. Band sessions for each of the three
harmonies completed four notes with no misses.

Use `--select-profile <name>` to create or select a local profile, N
in the catalog to switch among created profiles, and
`--profile <name> <songs-dir>` to launch temporarily with that profile.
The default profile keeps the prior root files. Named profiles place
settings, records, Practice history, and queue checkpoints under
`profiles/<name>`. The cross-process test restored different fret
bindings, -24 and +12 ms adjustments, separate Expert records,
and separate 5–7 and 7–9 second practice intervals.

The queue checkpoint is updated after a result or skip. On reopening
the launcher, Q displays the queue and Enter resumes at the saved
entry. The staged test finished song one, skipped song two, reopened
in a fresh launcher process, and completed song three with the saved
guitar/bass lineup. The first result, skip, and record were retained.

The Builder-to-runtime validation used The Memory Remains with its
local MIDI, guitar and vocal audio, and a copy of song.ini. Native
assembly required a song_id, so the copy received local ID 3000321.
The original files were used read-only. The Builder exported the
package, the runtime prepared and played a full four-second Practice
loop at 75%, and Easy Quickplay finished the full audio with 523 hits,
zero misses, five stars, and a persisted score of 233583. The
unaltered source INI was also passed to native assembly and rejected
with a diagnostic naming the missing song_id.

### Octave diagnostics, vocal duet, movable queue, and replays

Run `rb4pc-launcher.exe <songs-dir> --audit-vocal-octaves <short-name>`
to generate the per-phrase CSV. It reports the MIDI time range, the
first and last detected pitch overlapping a pitched target, the time
within 75 cents of the target or of an octave from it, undetected time
inside notes, and counts of authored pitched and speech-marked notes.
The 65% note hit threshold is unchanged. Octave-normalized hits are
diagnostic only and leave runtime scoring unchanged.

Dyer's Eve contained 41 phrases and 362 pitched notes. Pitch overlapped
37 phrases. The detector reported about 41.3 seconds without a pitch
estimate during pitched notes and 6.5 seconds close to a lower octave.
The Shortest Straw contained 85 phrases and 477 pitched notes, with
pitch overlapping 62 phrases, about 52.0 undetected seconds and 4.8
seconds near a lower octave. Neither MIDI had spoken markers. Raw
pitched hits were zero for both. Allowing octave matches in the report
would produce 17 and 2 hits, respectively, leaving most misses
unexplained by octave choice.

For vocal duet, use `--play <song> --vocal-part LEAD --duet-part HARM1
--duet-mics 0 1` with two distinct Windows input devices. One transport
drives two independent vocal sessions. The synthetic `--probe-vocal-duet`
run scored 4/4 on each correct input and 0/4 on each after swapping
them. Two physical microphones remain to be tested.

A saved Quickplay queue keeps an unavailable song's name and position.
The launcher marks it unavailable and continues to the next available
entry. The move probe took a fixture out of the library, reopened the
checkpoint, completed the next song, and verified the persisted
unavailable and completed outcomes.

Use `--record-replay <new-file>` on a solo five-lane Quickplay or
Practice launch and `--verify-replay <file>` with the same song to
reprocess the recorded inputs. Verification is headless and checks the
source MIDI hash, effective chart clock, note states, and score. An
attempt also records pauses, exit reason, and any simulation-only chart
change. The Quickplay probe replayed a paused, restarted attempt and
a finished 14-note attempt. The Practice probe replayed two 19-note
loops, including one with a pause.

`tools/validate-builder-runtime-batch.ps1` accepts a CSV manifest with
Name, Ini, Midi, Mogg, Mix, Difficulty, Start, and End columns, plus
paths to the Builder, launcher, and a fresh output directory. It saves
per-stage logs and report.csv for native assembly, package validation,
Practice, Quickplay, and record persistence.

The batch passed two generated fixtures with different audio layouts and
selected difficulties. It rejected a third case at native assembly
because song_id was missing; later stages were left unrun.

### Vocal activity, independent duet offsets, and band replay

Run `rb4pc-launcher.exe <songs-dir> --audit-vocal-activity <short-name>`
to write a phrase CSV beneath `vocal-activity-audit`. Each row measures
three mutually exclusive states across the whole phrase and separately
within authored notes. Below-gate time uses a DC-corrected mean-square
gate of 0.000025. Signal without pitch indicates activity above that
gate without a reliable pitch estimate. Detected pitch includes
estimates outside the target window. The report uses the existing
75-cent tolerance and 65% note hit threshold.

Dyer's Eve had 41 phrases with 1.128 s below the gate, 71.219 s of
signal without pitch, and 14.357 s with pitch. The Shortest Straw had
85 phrases with 0 s below the gate, 106.212 s of signal without pitch,
and 11.886 s with pitch. The original detector registered zero pitched
hits for both. These are phrase-window totals, including gaps between
authored notes within each phrase.

In Player Inputs, set DUET LEFT CAPTURE and DUET RIGHT CAPTURE in
milliseconds. The duet shows each microphone's latest signal state
and applies its offset independently. The synthetic probe
`--calibrate-duet 47 129` writes independent offsets, and
`--check-duet-calibration 47 129` checks them in a new process.
Both inputs scored 4/4 after reload. The offsets can also be set
directly with `--set-duet-delays 47 129`.

For visual replay, place recordings in `replays/<short-name>` under
the active profile and press Y for the selected song. Alternatively
use `--play <song> --show-replay <file>`. Space pauses, Left and Right
step by 50 ms, and R seeks to the next MIDI section or moves forward
five seconds when the chart has no later marker. The viewer follows the
primary part. Verification reads historical v2 and current v3 files.
Copy a recording only between packages that have the exact same MIDI.

Band Quickplay accepts `--record-replay` and uses v3 to preserve input
and final judgements for bass, drums, and vocals alongside the primary
five-lane instrument. It stores vocal pitch/activity observations and
audio recovery positions. The simulated four-player band test recorded
one pause and two output recoveries with Overdrive active. A separate
launcher process verified scores of 427 (guitar), 603 (bass), 500
(drums), and 400 (vocals), totaling 1930.

The historical cohort passed `--validate-library-launch` for the
v0.4600.0 and v0.5720.0 abcdefu assemblies and the original second-song
assembly of Só Os Loucos Sabem. A historical abcdefu Expert guitar record
reopened at 274076 and five gold stars. The v2 guitar replay and v2
Practice replay verified against the original MIDI hashes. The Practice
replay matched both 19-hit loops at 4906 points each. Store the local
cohort paths alongside the validation logs under build. Physical
Stratocaster input, its reconnection, and two physical microphones
still require hardware validation.
### Saved results, four-part replay view, and regression batch

Press Y on the Quickplay results screen to save the attempt in the
active profile. Select the song after restarting and press Y in the
catalog to open its recordings. Use Up or Down in a band replay to view
the guitar, bass, drum, or vocal part at the same position. The vocal
view shows the current phrase lyrics and its score and judgements.
The result and catalog probes use the same save and discovery functions
as the menus. Two probes saved a 14-hit keyboard run and a 14-hit
simulated GIP run. A fresh launcher process discovered both files and
verified their notes and scores.

For a matched audio-recovery comparison, use `--probe-band-baseline`
and `--probe-band-recovery` with the same `--simulate-band` lineup and
separate replay destinations. Both branches drive the simulated band at
fixed five-millisecond media-clock steps so rendering and output device
scheduling do not alter the timing of synthetic strikes. The recovery
branch adds two simulated losses while Overdrive is active.

`--probe-duet-stream` exercises lead and harmony together with 50 ms
and 150 ms of capture delay. It analyzes synthetic PCM before scoring,
mutes harmony for two notes, and expects lead 4/4 and harmony 2/4.

The batch script also accepts optional Songs and Song manifest columns.
Songs selects an existing library to test with the current runtime.
Song selects a package in that library and can be omitted when there
is only one. Leave Songs blank to assemble a new package with Builder.
Each case gets its own working directory and profile files. After a
successful Quickplay run, two new launcher processes check the record
score and discover and verify the replay. Report columns identify
the Build, Open, Practice, Quickplay, Record, and Replay stages.
### Full-song recovery and session continuity

Run solo Quickplay with `--simulate-gip --probe-song-baseline
--record-replay <file>`, then use `--probe-song-recovery` and a different
replay destination. Both modes step simulated GIP against the same
fixed media-clock grid. Recovery injects one output loss at the
midpoint of an authored sustain and another roughly half a second
before the audio ends. The comparison checks that the final replay
differs only in recovery metadata and verifies the result in a new
launcher process.

The abcdefu Expert bass chart scored 71662 with 144 hits and no misses,
both with and without recovery. Audio stopped at 158.575 and 176.377
seconds. This package's bass chart provided a longer sustain than
the guitar chart. Só Os Loucos Sabem Expert guitar scored 403666 with
841 hits and no misses after stops at 209.411 and 213.302 seconds.
The recordings preserve the fretted input through both sustain stops.

The controller recovery regression now supplies another controller
index while the original input is gone and sends a held fret and
strum on return. The transport waits for the original slot and neutral
controls. The fixture resumed with 14 hits and zero misses. Controller
identity here is simulated. Physical GameInput identification and
reconnection still need a device test.

`--probe-result-restart` abandons an attempt, restarts a second, finishes
a third, and posts the Y key to the result window. On restart of the
launcher, `--probe-catalog-key` posts Y in the library, opens the picker,
and verifies the finished attempt. Queue results also accept Y to save
a replay. Run `<songs> --probe-queue-save <band> [<solo>]` and then
`<songs> --probe-queue-resume <band> [<solo>]` in the same clean profile
to verify the saved position, lineup, solo record, and both replays.

`<songs> --probe-musical-duet <song>` uses the isolated vocal stem and
a separate synthetic HARM1 source built from the song's MIDI. It writes
`duet-phrases.csv` with per-phrase note hits before and after delay
compensation, plus frame counts for each activity state. The Memory
Remains test used 50 and 150 ms delays. With correct routing, the channels
scored 96 and 258 hits after correction, up from 83 and 104 before
correction. Swapping inputs gave 258 and 38 hits. Corrected scoring
matched undelayed reference scores for each source and routing.
### Queue crash recovery, audio routing, and device latency

The queue publishes the results list and next entry together in one
checkpoint replacement. `tools/validate-queue-crash.ps1` takes a
launcher, library, two distinct Expert guitar songs, and a fresh
output directory. It terminates its own launcher process immediately
before and after the replacement and relaunches from the same profile.
Before publication, the first entry is still pending. After publication,
the first result is already committed and the second entry is pending.
Both scenarios must finish with exactly two results in queue order.

During Quickplay, F6 cycles from Windows default output through explicit
waveOut devices and back to default. Playback is reopened at the stored
media frame. The gameplay clock and mix controls remain active across the
switch. The F6 probe routes from the default device selector to index 0,
using the same mix as its baseline (master 0.31 and guitar 0.42).
Both runs scored 3295 with 14 hits and zero misses, and their input and
judgement traces matched. The default route and index 0 can identify
the same physical output on a system with only one device.

The replay viewer now drives the chart from the MOGG output clock.
Pausing stops audio, and moving between sections reopens the source
at the selected playback position. Use `--probe-replay-audio <file>`
with the matching `--play` options to check pause, section seek, and
rewind. For legacy v2 and v3 Practice recordings the viewer plays the saved source
interval at normal speed. The Quickplay probes used the full abcdefu
bass and Só Os Loucos Sabem guitar recordings.

Keyboard and GameInput latency adjustments are separate profile values.
Player Inputs offers both settings and M opens calibration for the
selected device. Keyboard calibration uses Space, and GameInput
calibration accepts strumming on a compatible controller. The configured
device offset overrides the player offset while that input is active.
Profiles without a device offset retain the previous player settings.
For a simulation, save `--set-device-delays -35 -85` and reopen with
`--play <song> --probe-device-calibration`. The probe injected 35 ms
and 85 ms respectively and scored 14/14 with each saved adjustment.

Run `<songs> --validate-mixed-long-session <guitar> <bass> <band>`
from a clean working directory. The probe prepares a four-second guitar
Practice segment at 75%, loops twice, plays both solo songs completely,
and plays an Expert guitar / Hard bass / Medium drums / Easy vocals band
entry. Next, `--check-mixed-long-session` with the same three song names
verifies the queue, records, replays, and Practice history in a fresh process.
### Simulated Quickplay checkpoints, output names, and replay speeds

`--probe-song-checkpoint sustain <file>` and
`--probe-song-checkpoint overdrive <file>` save a deterministic solo GIP
checkpoint and print a marker for an external process to terminate the
launcher. Run `--probe-song-checkpoint resume <file> --record-replay <out>`
with the same song, instrument, difficulty and simulation settings.
The launcher validates the MIDI and MOGG hashes, reconstructs the
simulation through the saved media tick, checks score, sustain points,
hits, misses, held frets and Overdrive state, and opens audio at that
position. The Hard bass fixture's sustain and Overdrive runs stopped
at 5.020 s and 5.505 s respectively, then each produced a replay
byte-identical to the uninterrupted 1056-point run. This checkpoint
workflow applies to simulated solo GIP Quickplay.

Player Inputs lists output names from Windows waveOut. A preferred name
is stored in the active profile and used by Quickplay, Practice and the
replay viewer. A missing device name resolves to Windows default.
A device that fails to open is retried on the default output.

Replay version 4 stores the source start, source end and speed of
Practice attempts. The viewer uses the same pitch-preserving PCM
stretch as Practice and seeks through the prepared audio in source
time. Tests recorded and replayed the same two-second segment at 50%,
75% and 100%. Each version retained eight hits and passed pause, seek
and rewind. The existing signal test checks 440 Hz tone retention,
channel alignment, and stretched duration at the three speeds.
Versions 2 and 3 remain readable and play Practice at default speed.

Two named profiles were reopened with different player settings,
queue entries, local records and replay files. The output device
selection and the fallback setting remained independent between profiles.
`--validate-runtime-soak <solo> <band>` plays three rounds of solo,
band, Practice and replay in a single process and validates audio
duration, frame progress, saved queue results and replay counts.
### Music regression before archive and asset work

Run `tools/validate-builder-runtime-batch.ps1` with a fresh output
directory and `-RequirePass`. A case may select a historical library or
assemble a new song. Optional `Instrument` and `PracticeSpeed` columns
select GUITAR, BASS or DRUMS and 50, 75 or 100 percent. The gate checks
the transient song window, a Treino segment, full Quickplay, and separate
processes for the personal best and replay. Full Quickplay requires
zero misses, a hit count matching the imported track and difficulty, and
an audio elapsed time within one second of the source duration.
`ExpectedFailure` can designate Build or Open for a negative fixture.
`ExpectedDiagnostic` can additionally require a specific reason in the
case diagnostics. Unexpected failures cause a nonzero exit after the
per-case CSV and logs have been written.

The local archive round-trip is separate from scoring. Assemble a
native song, build both development and production PC archives, mount
the production archive and read its RBMID record through
`rb4pc-runtime-probe`. Extract the development archive to a new directory
and compare every source file's SHA-256 with the extracted version.
Run the launcher package check on the extracted evidence. The runtime's
gameplay takes its chart from notes.mid. The native RBMID probe can
independently correlate the archive's RBMID with that source chart.

For follow-up asset families, keep the original authoring package and
the generated archive local. Use the successful runtime music suite as
the reference when introducing a new reader or a change to HDR/ARK.
Physical instruments, microphone capture, and original-game playback
remain independent validation steps.