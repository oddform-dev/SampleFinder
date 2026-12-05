# Agent and developer instructions

1. Scan only folders explicitly selected by the user.
2. Never modify, move, rename or delete source audio files.
3. Never store audio payloads, full waveforms or full spectrograms in SQLite.
4. Do not sacrifice retrieval quality for a smaller database without measured evaluation.
5. No detached worker threads; all jobs require explicit lifetime and cancellation.
6. Never block the audio callback on I/O, database, decoding, search or locks.
7. Pin JUCE and dependencies to reviewed versions/commits.
8. Keep cloud builds reproducible.
9. Do not claim features or tests work without evidence.
10. Implement small testable milestones.

Before coding, inspect project state and docs, state intended changes and acceptance criteria. Add tests, run checks, report exact results and distinguish CI checks from FL Studio testing.

Use RAII, explicit error handling, version persisted feature formats, and safe message-thread handoff.