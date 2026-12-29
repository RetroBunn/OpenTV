/*
 * TruVoice as a library.
 *
 * A flat C API over the decompiled Centigram TruVoice engine, meant for
 * screen readers and anything else that wants the synthesizer without
 * SAPI: no COM, no registry, no window messages, no threads, and no audio
 * device.  The caller drives synthesis on its own thread and plays the
 * samples itself, which is what a screen reader wants -- it already owns
 * its output device, its ducking and its cancellation.
 *
 * The shape is deliberately close to eSpeak's: one callback receives audio
 * and index marks interleaved in stream order, and returning non-zero from
 * it aborts synthesis at once.
 *
 *   tvtts_synth *s = tvtts_create(11025);
 *   tvtts_set_voice(s, 0);
 *   tvtts_speak_utf8(s, "Hello world.", on_event, NULL);
 *   tvtts_destroy(s);
 *
 * Thread safety: a tvtts_synth is not thread safe; give each thread its
 * own.  tvtts_add_lexicon is process-global (the engine's user lexicon is
 * a single static table) and is not thread safe against anything.  A voice from
 * tvtts_define_voice is every synth's too, and is not to be changed while one of
 * them is speaking with it.
 */
#ifndef TVTTS_H
#define TVTTS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) && defined(TVTTS_SHARED)
#  ifdef TVTTS_BUILD
#    define TVTTS_API __declspec(dllexport)
#  else
#    define TVTTS_API __declspec(dllimport)
#  endif
#else
#  define TVTTS_API
#endif

/* Everything is cdecl, and the DLL exports undecorated names, so ctypes
 * and P/Invoke can bind it without a mangled-name dance. */
#define TVTTS_CALL

typedef struct tvtts_synth tvtts_synth;

enum {
    TVTTS_AUDIO = 0,   /* samples are ready */
    TVTTS_MARK  = 1,   /* synthesis reached an index mark */
    TVTTS_END   = 2    /* end of this utterance; no samples follow */
};

/*
 * One event.  Audio and marks arrive in stream order, so when a mark
 * arrives the caller has already been handed every sample that precedes
 * it: queue the audio, remember sample_pos, and raise the bookmark when
 * the play cursor passes it.
 *
 * Every field is 32 bits or smaller and the struct has no padding holes on
 * any normal ABI, so it binds from other languages without surprises.
 */
typedef struct {
    int32_t        type;        /* TVTTS_AUDIO / TVTTS_MARK / TVTTS_END */
    uint32_t       count;       /* TVTTS_AUDIO: number of samples */
    const int16_t *samples;     /* TVTTS_AUDIO: signed 16-bit mono, host order */
    uint32_t       mark;        /* TVTTS_MARK: the value from the escape */
    uint32_t       sample_pos;  /* samples emitted before this event */
} tvtts_event;

/* Return non-zero to abort synthesis immediately. */
typedef int (TVTTS_CALL *tvtts_callback)(const tvtts_event *ev, void *user);

/* rate is 11025 (the engine's native rate) or another of those that
 * tvtts_sample_rate_hz has, in hertz.  NULL on failure. */
TVTTS_API tvtts_synth *TVTTS_CALL tvtts_create(uint32_t sample_rate);
/* The same, in a given language: "en", "de", "fr", "es", "it", "en-GB", "zh".
 * tvtts_create is this with the first language the library carries, which is English. */
TVTTS_API tvtts_synth *TVTTS_CALL tvtts_create_lang(uint32_t sample_rate,
                                                    const char *lang);

/*
 * Output rate, as an index rather than a number of hertz, because there are
 * these and no others.
 *
 *   TVTTS_SR_8K    8000 Hz, the original's narrowband set, for telephony
 *   TVTTS_SR_11K  11025 Hz, what TruVoice shipped as its desktop rate
 *   TVTTS_SR_16K  16000 Hz, and the rest are OpenTV's own
 *   TVTTS_SR_22K  22050 Hz
 *   TVTTS_SR_32K  32000 Hz
 *   TVTTS_SR_44K  44100 Hz
 *   TVTTS_SR_48K  48000 Hz
 *
 * 11 kHz is the default and is what people know the voices to sound like;
 * 8 kHz is the same voices resampled by the synthesizer itself rather than
 * afterwards.  From 16 kHz up the synthesizer goes on at 11 kHz, so the
 * voices are the same ones, and a second synthesizer beside it makes what is
 * over 5.5 kHz (docs/LIBRARY.md, "The wide-band filter").
 *
 * Changing rate re-initialises the filters and the output stage, so it is
 * refused part way through an utterance: call it between them.  Voice,
 * pitch, rate and volume are preserved across it.  Returns 0, or -1 if the
 * synth is null, the index is not one of these, or an utterance is in
 * progress.
 */
#define TVTTS_SR_8K   0
#define TVTTS_SR_11K  1
#define TVTTS_SR_16K  2
#define TVTTS_SR_22K  3
#define TVTTS_SR_32K  4
#define TVTTS_SR_44K  5
#define TVTTS_SR_48K  6

TVTTS_API int TVTTS_CALL tvtts_set_sample_rate(tvtts_synth *s, int which);
TVTTS_API int TVTTS_CALL tvtts_get_sample_rate(const tvtts_synth *s);
/* The output rates in hertz, as tvtts_set_sample_rate indexes them.  0 for
 * any other index. */
TVTTS_API uint32_t TVTTS_CALL tvtts_sample_rate_hz(int which);
TVTTS_API void TVTTS_CALL tvtts_destroy(tvtts_synth *s);

/*
 * Speak.  Blocks until the utterance finishes or the callback aborts it.
 * Returns 0 when it finished, 1 when the callback stopped it, negative on
 * error.  The synth is left ready for the next call either way.
 *
 * The engine reads cp1252, which is the encoding SAPI's WideCharToMultiByte
 * handed it; the utf8 and utf16 entry points convert the same way, so a
 * character the engine cannot represent becomes '?' exactly as it did then.
 * tvtts_speak_bytes takes cp1252 directly, for callers that already have it.
 */
TVTTS_API int TVTTS_CALL tvtts_speak_utf8(tvtts_synth *s, const char *text,
                                          tvtts_callback cb, void *user);
TVTTS_API int TVTTS_CALL tvtts_speak_utf16(tvtts_synth *s, const uint16_t *text,
                                           tvtts_callback cb, void *user);
TVTTS_API int TVTTS_CALL tvtts_speak_bytes(tvtts_synth *s, const void *text,
                                           uint32_t len, tvtts_callback cb,
                                           void *user);

/*
 * Phonemes, in the engine's own alphabet: one character per phoneme, with
 * "1" and "2" marking primary and secondary stress, so "hello" is "HeLO1".
 * The alphabet is the engine's internal one, not ARPABET and not the
 * bracket notation ("[HH AH L OW]") the rule interpreter also understands.
 *
 * This is the 5.1 builds' tts_SpeakPhoneme, which is a wrapper that puts
 * ESC[1I in front of the string and ESC[0I after it and speaks the result;
 * the escape is in this engine too.  Round-tripping is close but not exact:
 * speaking the phonemes tvtts_text_to_phonemes gives for "hello" is byte
 * for byte the same as speaking the word, while for some other words the
 * final intonation differs slightly.  See docs/VOICES.md.
 */
/*
 * Drive the synthesizer directly, one parameter frame per 10 ms.
 *
 * `frames` is `n_frames` groups of TVTTS_FRAME_TRACKS bytes, one group per
 * frame, in the track order documented in docs/VOICES.md: 0..8 amplitudes and
 * source controls, 9..12 the formant frequencies F1..F4, 13..17 bandwidths with
 * 17 the pitch period, 18..21 source parameters.  A value is clamped by the
 * engine the same way the escape path clamps it.
 *
 * This bypasses the text front end and stages 0 to 3 completely: nothing is
 * read, no phoneme is looked up, and the frames go where stage 3 would have put
 * them.  It is the way to synthesize something the front end has no notion of
 * -- a language it was never taught, or a held note -- without splicing
 * separate utterances together, which restarts the glottal phase at every join.
 *
 * English only, as the phoneme entry points are.  Returns 0, or non-zero if the
 * callback aborted.
 */
#define TVTTS_FRAME_TRACKS 22
TVTTS_API int TVTTS_CALL tvtts_speak_frames(tvtts_synth *s,
                                            const uint8_t *frames,
                                            uint32_t n_frames,
                                            tvtts_callback cb, void *user);

TVTTS_API int TVTTS_CALL tvtts_speak_phonemes(tvtts_synth *s,
                                              const char *phonemes,
                                              tvtts_callback cb, void *user);

/*
 * The other direction: what the engine would say for this text, in that
 * same alphabet.  Written NUL-terminated into buf, snprintf-style -- the
 * return is the number of bytes needed including the terminator, so a
 * short buffer is truncated but the return still says how much was wanted,
 * and buf may be NULL (with cap 0) purely to ask the size.  Returns -1 if
 * the arguments are bad or it ran out of memory.
 *
 * The engine only produces the trace as a side effect of synthesizing, so
 * this runs the text through and throws the audio away: it costs what
 * speaking would, and it advances the synth exactly as a tvtts_speak call
 * does.  Settings are left alone.
 */
TVTTS_API int TVTTS_CALL tvtts_text_to_phonemes(tvtts_synth *s,
                                                const char *text,
                                                char *buf, uint32_t cap);

/*
 * Every utterance begins with the synthesizer at rest: TVTTS_LEAD_FRAMES frames
 * of its tracks' starting values, which are silence, before the first frame
 * anybody asked for.  So the audio of the first frame given to
 * tvtts_speak_frames starts that many frames into what comes back, and a frame
 * is a hundredth of the sample rate rounded down: 110 samples at 11025 Hz, 80
 * at 8000.
 */
#define TVTTS_LEAD_FRAMES 12

/*
 * Phonemes in, frames out: the other side of tvtts_speak_frames.  The string
 * is spoken as tvtts_speak_phonemes speaks it, and instead of its audio the
 * callback is handed every frame the synthesizer reads for it, TVTTS_FRAME, and
 * the start of every phoneme it plays, TVTTS_PHONEME.  That is after the rules
 * have run, so a phoneme they put in is there and one they took out is not; a
 * pause, a breath or a held tone is a phoneme of its own, a space.
 *
 * Frames are numbered from 0, the first after the lead, and a phoneme's `frame`
 * is the first of its own.  A phoneme arrives before its first frame, and
 * TVTTS_END comes last, with `frame` the number of frames there were.  The
 * closing pause can come as several, and the last of them can start past the
 * last frame: the synthesizer stops part way into the closing silence.  The
 * tracks are the 22 bytes as the synthesizer reads them, before a voice's
 * adjustments are made to them -- the form tvtts_speak_frames takes -- so on a
 * synth set the same way, the frames handed back say the same thing again.
 * That is the use: take a phrase's frames, change their timing or their pitch,
 * and speak them.  With TVTTS_EXT_FINE a rate faster than the voice's own, or slower
 * than 120, is made by how fast the frames are read, so what comes is each frame once,
 * as at the voice's own rate or at 120.
 *
 * It costs what speaking costs and leaves the synth as speaking does.  Returns
 * 0, 1 if the callback stopped it, or negative on bad arguments or if it ran
 * out of memory.  English only, as the phoneme entry points are.
 */
enum {
    TVTTS_FRAME   = 3,      /* a frame the synthesizer read */
    TVTTS_PHONEME = 4       /* a phoneme starts */
};

typedef struct {
    int32_t        type;     /* TVTTS_FRAME, TVTTS_PHONEME or TVTTS_END */
    uint32_t       frame;    /* the frame, or the first of the phoneme's */
    const uint8_t *tracks;   /* TVTTS_FRAME: TVTTS_FRAME_TRACKS bytes */
    uint32_t       phoneme;  /* TVTTS_PHONEME: its symbol, ' ' for a pause */
    uint32_t       stress;   /* TVTTS_PHONEME: 1 primary, 2 secondary, else 0 */
} tvtts_frame_event;

/* Return non-zero to stop.  It must not call back into the same synth. */
typedef int (TVTTS_CALL *tvtts_frame_callback)(const tvtts_frame_event *ev,
                                               void *user);

TVTTS_API int TVTTS_CALL tvtts_phonemes_to_frames(tvtts_synth *s,
                                                  const char *phonemes,
                                                  tvtts_frame_callback cb,
                                                  void *user);

/*
 * tvtts_speak_frames, with a pitch finer than track 17 can give.  That byte
 * holds the pitch halved, and the synthesizer makes it a whole number of
 * samples to the period, so the pitch a frame asks for and the one it gets can
 * be some way apart -- about a third of a semitone near 400 Hz.  Here
 * `periods[i]` is how long each period of frame i lasts, in place of the
 * period its pitch would make, in TVTTS_PERIOD_UNIT to the sample; 0 leaves a
 * frame to its pitch.
 *
 * The generator begins a period on a sample, so a period with a fraction in
 * it is played as whole periods, each one a sample longer whenever the
 * fractions have added up to a sample, and over any stretch they last as long
 * as asked.  That is the pitch exactly.  With TVTTS_EXT_GLIDE on, the pulse of
 * each period is moved on to where its period begins, between two samples, and
 * the voice is as smooth as it is at a whole period.  With it off every pulse
 * begins on a sample, which on a voice with no jitter of its own, at a high
 * pitch, is a pattern of periods a sample apart that can be heard as
 * roughness.
 *
 * A period counts on a voiced frame, one whose voicing (track 0) and pitch
 * (track 17) are both above 0, and it carries the voice's jitter: the engine
 * jitters track 17's pitch as it does in speech, and the period moves by the
 * same proportion.  So a creaky voice keeps its creak, a voice without jitter
 * (Peter, Frank) plays the period exactly, and a frame given a period should
 * keep its pitch in track 17 too, which is what says how deep the jitter goes.
 * How loud and how long its pulses are comes from the period as it is given,
 * fraction and all, so one that moves, as for vibrato, does not step or click.
 *
 * The engine's own pitches make periods of 22 to 221 samples at 11025 Hz, 16
 * to 161 at 8000: 510 to 50 Hz.  A period given can go past them both ways,
 * as long as the 255.99 samples 16 bits of 256ths reach, and as short as 7
 * samples, which a shorter one is held to.  Under 22 a frame can ask for a
 * glottal pulse shorter than any in the engine's table, and gets the
 * shortest there is, 6.3 samples; the voicing keeps its level to about 9
 * samples, D6 at 11025 Hz, and under 8 the source's own scaling by the period
 * halves it.  At 16000 Hz and up the engine is still at 11025, and it is
 * samples of that which a period is given in.  `periods` may be NULL, which
 * is tvtts_speak_frames.  English only.
 */
#define TVTTS_PERIOD_UNIT 256
TVTTS_API int TVTTS_CALL tvtts_speak_frames_periods(tvtts_synth *s,
                                                    const uint8_t *frames,
                                                    const uint16_t *periods,
                                                    uint32_t n_frames,
                                                    tvtts_callback cb,
                                                    void *user);

/*
 * Index marks.  The engine takes them inline in the text, so a caller with
 * a sequence of (text, bookmark) pieces writes the escape between them.
 * Writes at most 16 bytes including the terminator and returns the length,
 * or 0 if the buffer is too small.
 */
TVTTS_API int TVTTS_CALL tvtts_mark_sequence(char *buf, size_t cap, uint32_t mark);

/*
 * A pause, for the same reason: the engine takes one inline, in hundredths
 * of a second, biased by 49.  Rounded down to a hundredth and clamped to
 * the 2060 ms the engine can express.  Writes at most 16 bytes including
 * the terminator and returns the length, or 0 if the buffer is too small.
 */
TVTTS_API int TVTTS_CALL tvtts_break_sequence(char *buf, size_t cap, uint32_t ms);

/*
 * Speak punctuation rather than pause on it: with this on, the comma and
 * period of "Hi, there." are said aloud.  It is a flag, so it stays on
 * until turned off -- including into later utterances on the same synth.
 *
 * It does not spell anything.  There is no need to: the engine already
 * names a letter given on its own, so "A" alone says "ay" rather than the
 * article.  What loses that is putting any escape after the letter, which
 * makes it no longer the last word -- so a caller wanting a letter named
 * should end the text with the letter.
 */
TVTTS_API int TVTTS_CALL tvtts_punctuation_sequence(char *buf, size_t cap, int on);

/*
 * Pitch and rate part way through an utterance, for the prosody a caller
 * puts on a capital letter or an emphasised word.  Both take the same units
 * as tvtts_set_pitch and tvtts_set_rate and clamp to what the engine can
 * usefully do: pitch 50..400, rate whatever the extensions that are on allow (see
 * TVTTS_RATE_MIN below).
 */
TVTTS_API int TVTTS_CALL tvtts_pitch_sequence(char *buf, size_t cap, int pitch);
TVTTS_API int TVTTS_CALL tvtts_rate_sequence(char *buf, size_t cap, int wpm);

/*
 * The engine's rate is a 26-row table, picked by (wpm - 46) / 8, so it
 * takes 46..253 words per minute in steps of eight -- and only those.
 *
 * Below 46 the subtraction is done unsigned and wraps, giving an index
 * of about 0x1fffffff and a wild read: the original crashes there and so
 * does this, so tvtts_set_rate raises anything lower to 46.  Above 253
 * the index runs past the end of the table and the engine reads whatever
 * follows it, which sounds nothing like speeding up -- a sentence at 254
 * comes out ten times longer than at 253.  That is the original's own
 * behaviour, reproduced exactly, so it is left alone rather than clamped;
 * callers that want speech rather than fidelity should stay inside the
 * range.  46..76 all select the slowest row.
 */
#define TVTTS_RATE_MIN 46
#define TVTTS_RATE_MAX 253

/*
 * With TVTTS_EXT_RATE on -- which is the default -- the ceiling moves to
 * TVTTS_RATE_MAX_EXT.  The original's 26 rows are untouched, so 46..253
 * sounds exactly as it always did; above that OpenTV shortens durations
 * instead, which the original never did because it had no rows there at
 * all.  It tops out around three and a half times the speed of 150 wpm,
 * where the per-phoneme minimum durations in g_phone_dur stop it going any
 * further.
 */
#define TVTTS_RATE_MAX_EXT 400

/*
 * And with TVTTS_EXT_FINE on too, which is also the default, it goes from here to
 * here, and every word a minute in between is a speed of its own.
 */
#define TVTTS_RATE_MIN_FINE 10
#define TVTTS_RATE_MAX_FINE 600

/*
 * A rate as a speed, in thousandths of the voice's own, and the other way about.
 * Words a minute are each engine's own idea of them, and not even of one kind: what
 * is faster by a tenth in one place is faster by nothing in another.  A slider that
 * is to move evenly should move in speed.  Both hold to the range the extensions that
 * are on allow, and answer -1 for a voice there is not.
 */
TVTTS_API int TVTTS_CALL tvtts_rate_of_speed(int voice, int permille);
TVTTS_API int TVTTS_CALL tvtts_speed_of_rate(int voice, int wpm);

/*
 * OpenTV extensions: behaviour this project adds that the 1997 engine did
 * not have.  All are on by default.  Clearing them gives the original
 * exactly, which is what the test corpus runs so that its byte-for-byte
 * comparison keeps proving the decompilation correct.
 *
 * Process-wide rather than per-synth, like tvtts_add_lexicon.
 */
/*
 * TVTTS_EXT_RATE: rate above the table actually speeds up.
 *
 * Every engine turns words per minute into a table row with (wpm - 46) >> 3 and
 * then reads off the end of the table above it, which is nonsense in each but
 * differently shaped nonsense.  English gets slower in steps that stop meaning
 * anything; the Spanish engine feeds three tables of different lengths -- 26,
 * 24 and 16 rows -- so at 254 wpm it comes out longer than at 253, and by 300
 * it says a whole sentence in a tenth of a second.  Italian reads a pattern of
 * bits as a percentage and comes to all but a standstill, and so does German, and
 * French to a standstill altogether.
 *
 * With the flag on, each table is held inside its own length and durations are
 * scaled down past the last row instead, to 40% by 400 wpm.  Every row the
 * table really has is untouched, so English, Italian, German and French are
 * unchanged to 253 wpm and Spanish to 237 -- the latter is lower only because its
 * phoneme table is two rows shorter.
 */
#define TVTTS_EXT_RATE  0x1u

/*
 * TVTTS_EXT_CLARITY keeps fast speech from slurring.  With TVTTS_EXT_FINE the formants
 * change with every frame once a frame is made shorter than three quarters of its
 * length, where in the original they change only when a period of the voice begins,
 * and in a low voice that skips most of them.  Without it, and in English only, it
 * widens the formants' bandwidths and narrows the pitch as the rate climbs past 253.
 *
 * It does nothing at or below a voice's own rate.  Both are after Tamas Geczy's
 * TGSpeechBox (MIT) -- see NOTICE.
 */
#define TVTTS_EXT_CLARITY 0x2u

/*
 * TVTTS_EXT_PITCH lifts the Spanish engine's pitch ceiling to the English
 * engine's.  Stage 2 clamps every node's pitch before storing it, and the 1995
 * engine clamps to 50..200 where the 1997 one clamps to 50..500 -- but both
 * DLLs ship the same ten-voice table, in which Carlos is 203 and Josefa 208.
 * Those two voices are above their own engine's ceiling, so every node of their
 * contour is pinned to it and they speak in a monotone; the rest lose the top of
 * their range wherever the contour reaches for it.
 *
 * What the flag changes is one constant, to the value the other generation of
 * the same engine uses, and the byte the pitch is stored in has always had the
 * room: it holds half the pitch, so 500 is what fits and 200 never needed the
 * limit.  Nothing here is invented -- it is the 1997 engine's own number.  It
 * does nothing to English, which already clamps there.  Italian clamps its
 * nodes there too but the line its contour falls along at 400, and with the
 * flag on that is 500 as well; German has that same ceiling of 400; and French has
 * one of 240.
 */
#define TVTTS_EXT_PITCH 0x4u

/*
 * TVTTS_EXT_CONTOUR keeps the Spanish, German and French engines' intonation as
 * the pitch moves.
 *
 * Those engines build their pitch contour by adding fixed numbers of hertz to the
 * base pitch, so the excursion is an interval only at the pitch the voice was
 * tuned at.  Raise the pitch and the same few hertz shrink to nothing: at 400
 * the contour spans 2.7 semitones where at 160 it spanned 5.8, and the voice
 * goes flat while keeping its speed and timbre.  The 1997 English engine takes
 * its excursion as a fraction of the pitch instead, so its intonation holds
 * wherever the voice is put.
 *
 * With this on, the excursion the engine works out is scaled by the pitch
 * against a fixed reference of 85 -- the pitch at which Spanish's
 * contour and the 1997 engine's already agree, measured rather than chosen.
 * The reference is one number for every voice, because neither engine's contour
 * depends on which voice is speaking, so at a given pitch they all stay equally
 * inflected.  At 85 itself nothing changes at all.  It does nothing to English,
 * which never had the problem, or to Italian, whose contour is in semitones.
 */
#define TVTTS_EXT_CONTOUR 0x8u

/*
 * TVTTS_EXT_FLOOR lets the 1995 engines, Spanish, Italian, German and French,
 * reach the bottom of their range.
 *
 * They treat a pitch track under 60 as an error and substitute 65 --
 * a low C, 65.41 Hz, which is audibly where their bottom stops.  The 1997 English
 * engine has no such check, and nothing needs it: Stage 2 has already clamped
 * the track to 50, which is the floor English works down to and a period the
 * same arithmetic handles there.
 *
 * It matters most for the lowest voice of a language.  Jorge and Sidney both
 * sit at pitch 50, and without this only Sidney can get there; Jorge stops a
 * fifth short and loses the bottom of every fall.  It does nothing to English.
 */
#define TVTTS_EXT_FLOOR 0x10u

/*
 * 0x20 was TVTTS_EXT_SING, the singing commands and `[:phone TruVoice on|off]`,
 * which went with singing.  It is left unassigned rather than reused, so that a
 * mask saved with it set cannot come to mean something else.
 */

/*
 * TVTTS_EXT_CAMEL reads a word written in camel case as the words it is made
 * of: `CamelCase` is said as `Camel Case`, `helloWorld` as `hello World`, and
 * `HTMLParser` as `HTML Parser`.
 *
 * The engine has no notion of it.  A capital inside a word reaches the
 * letter-to-sound rules and changes nothing: `CamelCase` renders byte for byte
 * what `camelcase` renders, so the two words run together as one.  NVDA splits
 * such words before they ever reach a driver, which is why the add-on has
 * always sounded right and TVPad did not; this puts the same
 * behaviour under every front end at once.
 *
 * The rule is the conventional one, on ASCII letters and digits: a space goes
 * before a capital that follows a lowercase letter or a digit, and before a
 * capital that follows another capital and is itself followed by a lowercase
 * letter -- that second case is what keeps `HTMLParser` from becoming
 * `H T M L Parser`.  An all-capitals word is left alone.
 *
 * Text only.  tvtts_speak_phonemes is not touched, because a capital means
 * something else in the phoneme alphabet.
 */
#define TVTTS_EXT_CAMEL 0x40u

/*
 * 0x80 was TVTTS_EXT_JA_ROMAJI, which belonged to the Japanese front end and
 * was shelved with it (see README).  It is left unassigned so that it can come
 * back as it was.
 */

/*
 * TVTTS_EXT_VOICE lets the German engine's last voice, Marga, be chosen.
 *
 * Marga is in CGRM_DE.DLL whole -- name, pitch, speed and tract -- and an escape
 * in the text, ESC[9V, reaches the voice.  But the list of modes the DLL shows
 * SAPI stops at nine, and the engine's own call for choosing a voice ignores the
 * tenth, so no SAPI 4 program could ever select it.  With the flag on it can be
 * chosen like any other.  It does nothing to the other languages, all of which
 * offer their ten.
 */
#define TVTTS_EXT_VOICE 0x100u

/*
 * TVTTS_EXT_FINE makes every word a minute a rate of its own, and the range wider.
 *
 * Without it a rate is one of 45 rows, eight words a minute apart: many are no
 * faster than the one before, and some up to a quarter faster.  With it what is in
 * between is made by reading the parameter tracks faster or slower than one frame a
 * hundredth of a second, as SoftVoice does it: every frame stays a full hundredth of a
 * second, formants and pitch are interpolated between the frames read, and amplitudes
 * averaged over those passed by, so nothing steps and nothing is dropped
 * (src/tv_retime.h, in every engine).
 *
 * Up to a voice's own rate a row's first word a minute is as it was, bit for bit, and
 * so is the voice's own rate.  Faster than that it is spoken as at its own, every sound
 * and pause and pitch of it, in less time, and not as the rows have it, which drop and
 * run together sounds and lose the shape of a sentence.  Slower than row 9 (118 wpm)
 * a voice is spoken as at row 9, more slowly, since the slower rows give the small words
 * full vowels and pitch peaks of their own; down to TVTTS_RATE_MIN_FINE, where it comes
 * out at about 10 words a minute.  The speed climbs to 5.6 times that of 150 at
 * TVTTS_RATE_MAX_FINE.  It needs TVTTS_EXT_RATE to be on as well.
 */
#define TVTTS_EXT_FINE  0x200u

/*
 * TVTTS_EXT_EXCLAIM has the Spanish, French, Italian and German engines exclaim.
 *
 * The English engine speaks a sentence that ends in an exclamation mark with a pitch
 * that begins high, dips, leaps on the last stressed word and falls.  Spanish and French
 * turn the mark into a full stop before they have chosen any pitch, and say the same
 * thing for both, and Italian and German make very little of it.  With this on, their
 * own melody is taken up and down as English's is: src/tv_exclaim.h.  It does nothing to
 * a sentence that ends in anything else, or to English, which needs none of it.
 */
#define TVTTS_EXT_EXCLAIM 0x400u

/*
 * TVTTS_EXT_LIMIT keeps the Spanish, French, Italian and German engines from popping.
 *
 * What they say last is a sample shifted left by three into sixteen bits, and one that is
 * too loud for that comes out with its sign turned over, which is a click.  It is rare as
 * the voices were set, and not where they have been moved: at a high pitch, or in a
 * sentence that is exclaimed, a harmonic comes to a formant.  With this on the level
 * is down for a fifth of a second from a sample that is over, by as much as it takes
 * (src/tv_limit.h), and nothing that fitted is changed.  In Spanish it keeps the filters
 * inside 32 bits too, which Josefa's could leave and then roar to the end of the sentence.
 */
#define TVTTS_EXT_LIMIT 0x800u

/*
 * TVTTS_EXT_LONG says all of a text, however long it is.
 *
 * Every engine takes its text into a ring of 4096 characters, and what it has no room for
 * it loses: the end of a long line, lines in the middle of a long text, and, where numbers
 * are turned into words, words.  The engines of 1995 can besides look for ever for the end
 * of what was cut.  With this on a text goes in as there is room for it.  One that fitted is
 * spoken as it was.  See src/tv_feed.h and src/tv_room.h.
 */
#define TVTTS_EXT_LONG  0x1000u

/*
 * TVTTS_EXT_NOISE keeps the noise of the Spanish engine in step with its voice.
 *
 * A K after a pause, as in ", que" or at the start of a sentence, is given two frames of
 * noise where the closure before it allowed for three, and the track that the noise of
 * every sound is on is a frame behind the others from there to the end of the utterance,
 * and another for each; or eight, before an r.  So its s and f and j come earlier and
 * earlier, by a tenth of a second after ten of them.  With this on the track catches up in
 * the sound after the K.  The K is as it was, and no other engine has it.
 */
#define TVTTS_EXT_NOISE 0x2000u

/*
 * TVTTS_EXT_WORDS has the engines say right the words that they get wrong.
 *
 * The English dictionary is of 1997, and what it does not have it reads by letter rules, which start
 * "closet" with "close", say "dev" as "deaf", and have never met a login or an inbox.
 * With this on it has a list of its own for them, lang/eng/data/en_words.txt, and "Log in."
 * is no longer read as a length in inches.  Words from tvtts_add_lexicon come first, as
 * they do before the dictionary.  Mandarin asks the same engine for the sounds of a word and has
 * these too; what British English says its own way is part of the language and does not
 * depend on this.
 *
 * In French a verb in -ent has a silent ending, as in "les gens peuvent", "vente" has its T,
 * the letter in "c\x9cur" is o and e, and some 1,300 words and forms of verbs come from
 * lang/fra/data/fr_words.txt.  The euro sign, "n°" and "M." are said as words
 * (lang/fra/port/symbols_fr.c).
 *
 * In Spanish the letter rules are good, and what goes wrong is numbers and signs: thousands
 * with a comma, sums of money, dates, units, a number that does not agree with its noun,
 * abbreviations, and short words in capitals.  They are written out for the engine, and
 * foreign words have a spelling that it reads right (lang/spa/port/symbols_es.c,
 * lang/spa/data/es_words.txt).
 *
 * In German the rules that take a word to pieces cut and stress it better
 * (lang/deu/engine/better.c), some 2,000 words come from lang/deu/data/de_words.txt, and
 * numbers, dates, sums, units, addresses, Roman numerals and short words in capitals are
 * written out (lang/deu/port/symbols_de.c).
 *
 * In Italian the stress of verbs with a pronoun, "mettersi", and of many other words is where
 * it belongs (lang/ita/engine/better.c, lang/ita/data/it_endings.txt), some 600 words come from
 * lang/ita/data/it_words.txt, and numbers, sums, units, dates, Roman numerals, addresses and
 * short words in capitals are written out (lang/ita/port/symbols_it.c).
 *
 * And in every language a space that does not break is a space.  The engines do not know it,
 * and run what is on either side of it together, so that in English "Hello world" with one was
 * a single word.  Where it keeps the thousands of a number together, as in 12 500, the number
 * is read as one (src/port/spaces.c).
 */
#define TVTTS_EXT_WORDS 0x4000u

/*
 * TVTTS_EXT_MELODY gives French the melody of French.
 *
 * The engine of 1995 has English's: a line that falls, with a little more on each accented
 * word.  French goes up at the end of a group of words, and lengthens the last syllable of
 * it; most of all at a comma, where the engine comes down as if the sentence were over.
 * And it sings every question the same, up to the end, where French does that to "Vous
 * venez ?" and begins high and comes down in "Où habitez-vous ?".  With this on French has
 * those, and the tune of each group of words is one that a French reader gave to a group like
 * it, with the pitch going up and down inside each vowel (lang/fra/engine/tune.c; NOTICE has
 * the credit for the recordings).  The other languages do not depend on it.
 */
#define TVTTS_EXT_MELODY 0x8000u

/*
 * TVTTS_EXT_VOWELS puts the French vowels where French speakers have them.
 *
 * The engine's "deux" is as open as its "neuf", its "tu" leans to English "too", its "si"
 * is an English one, and its "dans" is too far forward.  With this on thirteen vowels, and
 * the sounds that begin "hier" and "huit", have formants from between the published
 * measurements.  The consonants, the lengths and the pitch are as they were.
 *
 * In German it is one vowel, the long one of "schoen", which the engine has most of the way
 * back to that of "schon".
 *
 * In Italian an E and an O with the stress are open or closed as people say them, which the
 * spelling does not show and the engine guessed.  The two sounds of each letter are its own.
 */
#define TVTTS_EXT_VOWELS 0x10000u

/*
 * TVTTS_EXT_SPEAKERS gives the ten voices of the DLL in French, German, Italian and Spanish
 * the numbers of the American ones.
 *
 * French was tuned apart, and only its voices 0 and 3 have the American formants.  With this on Didier is Peter, Gustave Sidney, Guillaume Eager Eddie, Jérôme
 * Deep Douglas, Nicolas Biff, Gaston Grandpa Amos, Henri Melvin, François Alex, Madeleine
 * Wanda and Jacqueline Julia, in formants, pulse, pitch and speed, and with the tilt and the
 * fifth formant that the engine of 1995 has numbers for and does not read.  Fabrice has
 * every number of Frank's.
 *
 * German, Italian and Spanish have the American voices under other names already, all but three
 * or four numbers, and those are put right: the pulse of the seventh voice, and the breath and
 * a formant of the two women.  The tilt and the fifth formant are in their DLLs too, and as in
 * French nothing reads them there; with this on they are used.  German has the last two the
 * other way round, so Petra is Julia and Marga is Wanda.
 *
 * tvtts_voice_pitch and tvtts_voice_rate answer with these numbers when it is on.  A synth
 * keeps the pitch and the rate it was set to, so set them again after changing the flag.
 */
#define TVTTS_EXT_SPEAKERS 0x20000u

/*
 * TVTTS_EXT_GLIDE makes the voice slide where its pitch moves, as a tone generator does.
 *
 * Every engine has its pitch as a byte a hundredth of a second, in steps of 2 Hz, and
 * plays it as periods of whole samples, which at 11025 Hz are steps of 1 to 4 Hz more.
 * So a pitch that falls slowly fell in stairs, and one that moves quickly a step a frame.
 * With this on the pitch each frame asks for is smoothed twice over 12 ms, twice a frame,
 * and the periods are given in 256ths of a sample (src/tv_glide.h): a staircase is a
 * slope, a step a slide of about 40 ms, and a pitch held is held exactly.  Speech that is
 * faster than the voice's own rate has shorter slides, by as much as it is faster.  Nothing
 * is read ahead, so the timing is as it was.
 *
 * A period that is not a whole number of samples begins between two of them, and the
 * pulse of each is moved on by that part of a sample.  It is the engine's own pulse, and
 * one that begins on a sample is not changed, so a voice sounds as it did and is as smooth
 * at any pitch as at one of a whole period.  The periods that tvtts_speak_frames_periods
 * is given, and Mandarin's, begin between samples in the same way.
 *
 * It needs TVTTS_EXT_FINE to be on as well.
 */
#define TVTTS_EXT_GLIDE 0x40000u

/*
 * TVTTS_EXT_RHYTHM gives French, Spanish, German and Italian the timing that people give
 * them.
 *
 * The engine times French as English is timed, by the accent of each word: a consonant that
 * begins an accented syllable is a third longer than it is elsewhere, and S and F are half
 * as long again as the vowels beside them.  With this on every sound has the length that a
 * French reader gives it, by what it is, what is around it and where it is in its word, its
 * group of words and its phrase.  A long phrase with no comma has a short stop before its
 * verb or an "et", where a reader makes one.  And an e that is silent inside a word is
 * silent: "samedi" and "maintenant" have two syllables, and "vendredi" and "petit" keep
 * theirs.
 *
 * It is also as fast as people speak.  The engine's French is slow, at 3.8 syllables a second
 * at a voice's own rate, and with this on it is 5.65, pauses left out.  Every rate is as much
 * faster, 1.55 times, and the numbers for rates are what they were.  See
 * lang/fra/engine/rhythm.c.
 *
 * The Spanish engine has a dozen lengths for its vowels and few more for the rest.  With this
 * on every sound has the length that people from Latin America give it as they read, by what
 * it is, what is around it, the stress of its word and its place in the word and the phrase.
 * It is a quarter faster, at 6.1 syllables a second, which is as fast as people speak.  No
 * pitch is changed.  See lang/spa/engine/rhythm.c.
 *
 * German has the lengths that German readers give it, in the same way.  The engine is as fast
 * as they are, so its speed is what it was, and so is its pitch.  See
 * lang/deu/engine/rhythm.c.
 *
 * Italian has the lengths that Italian readers give it, in the same way, at the speed and the
 * pitch that it had.  Eight of its ten voices were left without the lengths of their consonants
 * and said them as short as could be; they have the same as the others with this on.  See
 * lang/ita/engine/rhythm.c.
 */
#define TVTTS_EXT_RHYTHM 0x80000u

/*
 * TVTTS_EXT_CONSONANTS gives French consonants as much noise as the other engines have.
 *
 * The noise of an S or a T is mostly over 4,000 Hz, and the French tables have nothing up
 * there, as if they were for the telephone, so an S is twenty decibels under the vowel beside
 * it.  In the other languages it is level with the vowel, or a little under.  And a P before a
 * vowel has no burst.  With this on each consonant has the spectrum and the loudness that it
 * has in the others.  And an R is not rolled: the engine has the voice of one before a vowel
 * beat 25 times a second.  See lang/fra/engine/noise.c, and Phone_R in sonorant.c.
 *
 * In Spanish it is the consonants that go by the sound beside them.  B, D and G are soft
 * inside a phrase and hard after a pause or a nasal, and an N before a K or a G is made
 * where they are; the engine took the beginning of every word for a pause.  See
 * lang/spa/engine/stage2.c.
 */
#define TVTTS_EXT_CONSONANTS 0x100000u

/*
 * TVTTS_EXT_PROMPT begins with the first sound.
 *
 * Every engine begins an utterance with its synthesizer at rest, for twelve frames, and
 * so with 120 milliseconds of silence at a voice's own rate.  There is more where the first
 * sound is a P or a T, and where the text begins with a comma, dots or a new line.  Whoever
 * asked for it hears that as the voice being slow to answer.  With this on, the text entry
 * points leave it out.  Only samples that are 0 are left out, and everything after them is
 * the same.  A mark before the first word is at 0.  With nothing to say there are no samples.
 *
 * A text that begins with a pause (tvtts_break_sequence) is left as it is, and so is all of
 * it at volume 0.  So is what
 * tvtts_speak_phonemes and tvtts_speak_frames say, whose callers count from the lead.
 */
#define TVTTS_EXT_PROMPT 0x200000u

#define TVTTS_EXT_ALL   0x3fff5fu

/*
 * What is on when nothing has said otherwise, which is currently all of it.
 * The two names are kept apart because they have differed before: an
 * extension that is a choice rather than a fix belongs in ALL and not here.
 */
#define TVTTS_EXT_DEFAULT TVTTS_EXT_ALL

TVTTS_API void TVTTS_CALL tvtts_set_extensions(uint32_t mask);
TVTTS_API uint32_t TVTTS_CALL tvtts_get_extensions(void);

/*
 * Pitch, in the engine's own units.  Stage 2 clamps every node it emits
 * to 50..500 and then stores the value halved in a byte, so 50..500 is
 * exactly what the engine can represent -- 500 is the largest pitch whose
 * half still fits.
 *
 * Outside it the base pitch is not ignored, because it is arithmetic on
 * the way in rather than the clamped value: a base below 50 still lifts
 * the accented nodes, and the audio keeps changing down to about 28 and
 * up to about 516 before it saturates.  None of that is a pitch the
 * engine can hold, though, so a caller wanting the range should use
 * these.  tvtts_set_pitch does not enforce them: the corpus checks the
 * original's behaviour at 40, which is outside.
 *
 * The inline escape is narrower still.  ESC[<n>p takes n 25..200 and
 * doubles it (preformat.c), so tvtts_pitch_sequence reaches 400 and no
 * further, whatever tvtts_set_pitch has been given.
 */
#define TVTTS_PITCH_MIN 50
#define TVTTS_PITCH_MAX 500

/* Settings.  These persist across utterances, as SAPI's did. */
TVTTS_API void TVTTS_CALL tvtts_set_voice(tvtts_synth *s, int voice);
TVTTS_API void TVTTS_CALL tvtts_set_rate(tvtts_synth *s, int wpm);
TVTTS_API void TVTTS_CALL tvtts_set_pitch(tvtts_synth *s, int pitch);
TVTTS_API void TVTTS_CALL tvtts_set_volume(tvtts_synth *s, uint32_t volume);

TVTTS_API int TVTTS_CALL tvtts_get_voice(const tvtts_synth *s);
TVTTS_API int TVTTS_CALL tvtts_get_rate(const tvtts_synth *s);
TVTTS_API int TVTTS_CALL tvtts_get_pitch(const tvtts_synth *s);

/* The voices, in the order the engine indexes them.  With more than one
 * language in the library they run on: English first, then the next language's,
 * and tvtts_voice_language says which language a voice belongs to.  A name is
 * UTF-8; only French has any that are not ASCII. */
TVTTS_API int TVTTS_CALL tvtts_voice_count(void);
TVTTS_API const char *TVTTS_CALL tvtts_voice_name(int voice);

/* ---- languages ----------------------------------------------------------- */
/*
 * The library carries one engine per language it has been taught, and a synth
 * speaks one of them at a time.  They are not variants of one engine: TruVoice
 * shipped five language DLLs and the 1995 four are a different generation from
 * the 1997 English one, so each is its own decompilation with its own object
 * layout.  What they share is this interface.
 *
 * A language is named by its code -- "en", "de", "fr", "es", "it", "en-GB", "zh" -- and
 * the voices are numbered across all of them, so a caller that only wants a list
 * of voices can ignore languages entirely and ask tvtts_voice_language which one
 * each voice speaks.
 *
 * Changing language builds a new engine and throws the old one away, so it
 * cannot be done part way through an utterance and returns -1 if tried.  The
 * settings that belong to the caller rather than to the engine -- rate, pitch,
 * volume, sample rate -- are carried across; the voice becomes the first one
 * of the new language, because a voice number means nothing outside its own.
 */
TVTTS_API int TVTTS_CALL tvtts_language_count(void);
TVTTS_API const char *TVTTS_CALL tvtts_language(int index);
/*
 * A language's name for a person to read: "American English".  Takes the code,
 * so it composes with tvtts_voice_language, and returns NULL for a code the
 * library does not carry.  The names come from what each DLL says it is -- its
 * version resource gives a LANGID, 0x0409 for CGRM_EN, 0x040a for CGRM_ES,
 * 0x0410 for CGRM_IT, 0x0407 for CGRM_DE and 0x040c for CGRM_FR -- except that
 * CGRM_ES says Spain and speaks "Latin American Spanish", with no th and no ll.
 */
TVTTS_API const char *TVTTS_CALL tvtts_language_name(const char *code);
TVTTS_API const char *TVTTS_CALL tvtts_voice_language(int voice);
TVTTS_API const char *TVTTS_CALL tvtts_get_language(const tvtts_synth *s);
TVTTS_API int TVTTS_CALL tvtts_set_language(tvtts_synth *s, const char *lang);

/* The engine's default rate and pitch for a voice, as SAPI reported them. */
TVTTS_API int TVTTS_CALL tvtts_voice_rate(int voice);
TVTTS_API int TVTTS_CALL tvtts_voice_pitch(int voice);

/* ---- voices of your own --------------------------------------------------- */
/*
 * A voice can be made out of any that the library has, by changing some of its
 * settings: how large the head is, how breathy it is, where its formants are.  What
 * there is to set is a list, for a program to show or to go through, and
 * docs/VOICES.md says what each one does.
 */
typedef struct {
    const char *key;        /* "head": to keep a setting by, and it does not change */
    const char *name;       /* "Head size", in English, for a person to read */
    const char *group;      /* "Voice": the settings of a group are together */
    const char *unit;       /* "%", "Hz" or "" */
    int32_t     min, max;
} tvtts_voice_param_info;

TVTTS_API int TVTTS_CALL tvtts_voice_param_count(void);
/* One of them, from 0; NULL past the last. */
TVTTS_API const tvtts_voice_param_info *TVTTS_CALL tvtts_voice_param(int param);

/*
 * What a voice has for the first `n` of them, into `values`, which may be NULL.
 * Returns how many there are, or -1 if there is no such voice.
 */
TVTTS_API int TVTTS_CALL tvtts_get_voice_params(int voice, int32_t *values, int n);

/*
 * Make a voice like `like`, one of the library's own, with these settings; whatever
 * is past `n` is as that voice has it.  A value out of its range is taken to the end of
 * it.  A voice with nothing changed is the one it was made from, sample for sample.
 *
 * Returns the number to give to tvtts_set_voice, or -1.  The number is not one that
 * tvtts_voice_count counts, and the voice has no name, but everything else here that
 * takes a voice takes it.  It speaks the language of `like`, and each language has room
 * for TVTTS_CUSTOM_VOICES at a time, in slots from 0: to define a slot again replaces what
 * was in it, for every synth.  A slot stays as it is until then.
 *
 * tvtts_set_voice does not move the pitch or the rate, for these as for any other
 * voice: ask tvtts_voice_pitch and tvtts_voice_rate for the voice's own.
 */
#define TVTTS_CUSTOM_VOICES 4
TVTTS_API int TVTTS_CALL tvtts_define_voice(int slot, int like, const int32_t *values, int n);

/*
 * Add a word to the user lexicon, as ITTSDialogs' lexicon editor did.
 * Process-global: it affects every synth in the process, including ones
 * created later.  Returns 0 on success.
 */
TVTTS_API int TVTTS_CALL tvtts_add_lexicon(const char *word, const char *phonemes);

/*
 * Reproduction knobs, for callers that need to match the original exactly.
 *
 * preformat and textin are the two front-end passes the original let you
 * turn off through the registry.  terminators is how many NUL bytes SAPI
 * put after the text; the feed routine branches on the total length, so it
 * changes the output.  The defaults (1, 1, 2) are what SAPI produced.
 */
/*
 * Which tokenizer the text goes through, as SAPI's "TextInMode" chose.  0 is
 * the ordinary one and what every caller wants; 4 is the mail reader, which
 * reads From:, Subject:, Date:, Cc: and Bcc: out of a message and announces
 * quoted passages.  The engine builds its tokenizer when the synth is made, so
 * this has to be set before the first utterance; it is here because the
 * original had it and the corpus covers it, not because a screen reader wants
 * it.
 */
TVTTS_API void TVTTS_CALL tvtts_set_textin_mode(tvtts_synth *s, int mode);

TVTTS_API void TVTTS_CALL tvtts_set_compat(tvtts_synth *s, int preformat,
                                           int textin, int terminators);

#ifdef __cplusplus
}
#endif

#endif
