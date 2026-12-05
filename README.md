# SampleFinder

Local-first VST3 sample similarity browser for one-shot audio.

Search modes:
- **Exact Match** — prioritize close acoustic resemblance.
- **Similar Vibe** — prioritize compatible timbre, transient character, spectral balance and decay.

The plugin indexes only folders explicitly selected by the user. Source audio stays in place. The local database stores compact descriptors and metadata, not audio payloads.

## Status
Phase 0: repository and build foundation. Search and indexing are not implemented yet.

## Target
Windows x64, VST3, JUCE/C++, GitHub Actions cloud builds, FL Studio manual acceptance testing.

See `docs/PRODUCT_SPEC.md`, `docs/ARCHITECTURE.md`, `docs/ROADMAP.md` and `CONTRIBUTING.md`.