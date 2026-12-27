# Offline PCM

Bind `hirsel.ai/audio_pcm@1` as `audio_pcm` with `authority: []`. The library uses only
`std@1`. Callers own file I/O. Samples are interleaved `f64` fractions of full scale.
`decode_wav` reads RIFF WAVE format tag 1 with 8, 16, 24 or 32 bits per sample.
`encode_wav` writes PCM16. A gain of 1 round-trips every PCM16 code.

This example prepares one mono cut for playback. It keeps the original sample rate,
returns headerless PCM16, a playback gain and the predicted linear peak in each
channel after centre panning. Check the peak against the desired ceiling before
using the gain. For a ceiling of −1 dBTP use `audio_pcm.pcm.gain_db(-1.0)?`.

```hirsel
fn prepare_cut(wav: Bytes, target_lufs: f64) -> Result[(Bytes, f64, f64), audio_pcm.pcm.Error] {
    let source = audio_pcm.pcm.decode_wav(wav, 1000000)?
    let mono = audio_pcm.pcm.mono(source.samples, source.channels)?
    let dry = audio_pcm.pcm.resample(mono, 48000, source.hz, Standard, 2000000)?
    let level = audio_pcm.pcm.momentary_max_48k(dry)?
    let gain = audio_pcm.pcm.gain_db(target_lufs - level)?
    let peak = 0.5 * gain * audio_pcm.pcm.true_peak(dry)?
    let raw = audio_pcm.pcm.pcm16_le(mono, 1.0)?
    Ok((take raw, gain, peak))
}
```

For multiple takes, split the mono frames before resampling. Use the maximum of
their levels to compute one gain, then check the largest peak with that gain.
The meter applies 48 kHz K weighting, a 400 ms window and half amplitude per
channel. Silence reads −300.691 LUFS. The peak estimate uses 4× interpolation.

`resample(x, up, down, quality, max_frames)` produces `ceil(len(x) * up / down)`
frames. Use `24000, 48000` to halve the sample rate or `100, 116` to play at
1.16× speed at the same rate. `Standard` matches the default Kaiser filter in
SciPy 1.14.1 resample_poly. `High` uses a longer filter for stronger alias rejection.
Each ratio term after reduction must be at most 192000.

`mix_into(mut dst, offset, layer, gain)` adds a whole mono layer without clipping.
A failed mix leaves the destination unchanged. PCM16 conversion applies linear
gain, rounds ties to even and saturates at the signed endpoints. For sample-peak
normalization to a target of `p` PCM counts, use `p / (32768.0 * sample_peak)`
as the gain when `sample_peak` is nonzero.

## Filter a stream

`decode_pcm16_le` converts each signed little-endian word to its value divided by
32768. It returns `BadLayout` for an odd byte count. Keep one filter per channel.
The same filter can process any sequence of mono chunks, including empty chunks.

```hirsel
let mut shelf = audio_pcm.pcm.high_shelf(48000, 1800.0, -13.5)?
let mut x = audio_pcm.pcm.decode_pcm16_le(first_chunk)?
let mut y = audio_pcm.pcm.decode_pcm16_le(second_chunk)?
audio_pcm.pcm.filter_biquad(mut shelf, mut x)?
audio_pcm.pcm.filter_biquad(mut shelf, mut y)?
audio_pcm.pcm.reset_biquad(mut shelf)
```

Use `filtered_biquad(mut state, samples)` to retain the source and return a
new filtered list in one pass. Both functions carry the same delays, accept
empty chunks and leave the state unchanged on error. The in-place function
uses no extra allocation and validates the whole chunk before writing.

For custom coefficients use `audio_pcm.pcm.biquad(b0, b1, b2, a1, a2)?` with
denominator `1 + a1 z⁻¹ + a2 z⁻²`. The constructor requires finite coefficients
and both poles inside the unit circle. Filtering rejects nonfinite inputs,
outputs or delays before changing the chunk or state. Reset clears both delays.

## Normalize a complete noise cut

Pass your seeded generator and its draw function, of type `fn(mut S) -> f64`.

```hirsel
let cut = audio_pcm.pcm.bandpass_noise(mut rng, normal, count, 48000, 130.0, 650.0)?
```

Each call starts both Butterworth sections at rest, draws one sample per frame,
and divides the result by its population standard deviation. It preserves the
mean offset under that scaling. The count must be at least two and the band must
lie strictly between DC and Nyquist. A zero-variance cut fails. Draws already
consumed on failure stay consumed.

For continuous filtering, keep both states returned by
`audio_pcm.pcm.butterworth_bandpass(rate, low, high)?` and apply
`filter_biquad` twice per chunk in the returned order. These sections have
unscaled numerators `[1, 0, -1]`. To match the complete cut, apply one common
gain after filtering every chunk.
