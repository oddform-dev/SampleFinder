# Architecture

## Components
- Plugin UI: reference, library roots, scan state, search mode, filters, results, preview and drag export.
- Application coordinator: owns scan/search jobs and cancellation.
- Library manager: manages explicitly selected roots and enumerates files.
- Audio decoder: decodes supported files to a common analysis representation.
- Feature extractor: deterministic, versioned compact descriptors.
- Audio classifier v1: local heuristic labels (Kick, Hi-hat, Clap, Snare, Percussion, Bass, Tonal / FX, Unknown); confidence is a heuristic score, not a calibrated probability.
- Local index: SQLite metadata and descriptor blobs.
- Search engine: candidate filtering and mode-specific ranking.
- Preview/export service: audition and DAW drag-out.

## Runtime rules
- Never block the audio callback on I/O, SQLite, decoding, analysis or unbounded locks.
- No detached threads. Jobs need explicit ownership, cancellation and safe shutdown.
- Worker-to-UI updates must be message-thread safe and validate object lifetime.
- Database writes should be batched. Runtime network access is not required.

## Proposed SQLite entities
`library_roots(id, canonical_path, added_at)`

`folders(id, root_id, relative_path)` with unique `(root_id, relative_path)`

`samples(id, folder_id, filename, extension, file_size, modified_time, duration_frames, sample_rate, channels, classification, classification_confidence, analysis_version, feature_blob, scan_state)` with unique `(folder_id, filename)`

Prefer normalized root + relative folder + filename over repeating full paths. Use prepared statements, foreign keys, explicit schema migrations and batched transactions.

## Feature storage
Feature blobs are versioned binary records with documented layout and quantization. Candidate features include normalized spectral bands, envelope landmarks, attack/decay, perceptual band energy, centroid/rolloff/flatness, noisiness/tonality and pitch where meaningful. Do not freeze an arbitrary 64-byte vector before quality evaluation.

## Ranking
Exact Match and Similar Vibe require separately tuned weighting and retrieval tests. Expose sub-scores internally for evaluation; only show a normalized similarity score after calibration.

## SQLite policy
Local database outside plugin bundle. Never store audio bytes. WAL only if measured workload benefits. Support index rebuild from source roots. Run integrity diagnostics deliberately, not on every UI interaction.

## Build
CMake; pin JUCE and dependencies; GitHub Actions Windows x64 Release build; package VST3 artifact. FL Studio acceptance is manual.

## Classification v1 limitations
The first classifier is a deterministic signal-statistics baseline, not a trained model. It analyses at most the first two seconds and uses broad frequency-band energy, crest factor, zero-crossing rate and duration. Its labels are provisional and must be evaluated against a manually labelled sample set before being used as hard search filters. Search should retain an Unknown/low-confidence path and allow manual correction in a later milestone.
