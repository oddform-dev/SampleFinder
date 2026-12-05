# Product specification

## Goal
Build a VST3 plugin that finds one-shot samples in user-selected local folders based on an audio reference. The interaction: load reference, search, audition, drag result into the DAW.

## Target environment
- Windows 10/11 x64
- VST3
- JUCE and C++
- Initial host acceptance: FL Studio
- GitHub Actions Windows runner for builds
- Audio analysis is local-only; no runtime cloud dependency

## Search modes
### Exact Match
Rank close acoustic resemblance using multi-resolution spectral envelope, transient/attack shape, decay, duration, band energy and pitch-related features when reliable.

### Similar Vibe
Rank useful sonic compatibility using broad spectral/timbral character, attack/sustain, decay, noisiness/tonality and frequency balance. This is not merely the same distance function under a different label.

## Library behavior
- Only explicitly selected roots are scanned.
- Support multiple roots.
- Add/remove roots without modifying source files.
- Cancellable background scans with progress and visible errors.
- Incremental scan using path, size and modified time; stronger content identity may be added selectively.
- Reconcile missing files safely.
- Prevent symlink/junction loops.

## Index budget
Target <=100 MiB per 100,000 typical one-shot entries, including SQLite overhead and core descriptors. This is a design target, not a measured result. Feature dimensionality and quantization must be validated against retrieval quality before freezing.

Store normalized paths/IDs, required file metadata, compact versioned feature blobs. Do not store audio payloads, full-resolution waveforms, full spectrograms, redundant descriptions or search-result caches.

## Non-goals for first milestone
Cloud audio processing, whole-disk scans, preset search, downloads, destructive source editing, runtime model downloads.