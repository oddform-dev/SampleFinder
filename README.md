# SampleFinder

Local-first Windows x64 VST3 plugin for finding one-shot samples by audio similarity.

## Current development state

Work in progress. Implemented in code: library scanning into a local SQLite index, signal-statistics analysis, DSP-feature search (Exact Match / Similar Vibe), and in-plugin preview playback.

**CLAP remains staged, not enabled as a production search path.** The ONNX Runtime DLL loading path is present, but full runtime/session initialization and embedding search require validation in the Windows VST3 host. Do not treat CLAP as production-ready until CI and FL Studio acceptance tests pass.

The `main` branch is an earlier baseline. `feature/audio-engine` contains the separate audio-engine proof of concept and benchmark tooling. These branches are not identical; review the active development branch when comparing implementation details.

## Repository layout

- `Source/` — VST3 plugin, UI, library manager, DSP analysis and CLAP engine.
- `Tools/` — isolated audio-engine POC, CLAP frontend and benchmark analyzer.
- `benchmarks/` — benchmark reports and instructions.
- `docs/` — product specification, architecture notes and roadmap.
- `.github/workflows/` — Windows VST3 build and audio-engine/benchmark workflows.

## Build and validation

Windows x64 VST3 builds run through GitHub Actions. The packaged plugin is intended for manual acceptance testing in FL Studio. A successful CI build does not by itself establish correct search ranking or host stability.

## Data and privacy

The plugin is designed to analyze audio locally. Users select the folders to index; source audio is not modified. Do not commit personal sample libraries, private audio collections, local databases, build outputs, credentials or API tokens.

## Documentation

- [Product specification](docs/PRODUCT_SPEC.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Roadmap](docs/ROADMAP.md)
- [Contribution notes](CONTRIBUTING.md)
- [Audio-engine POC](Tools/README.md)
- [Benchmark reports](benchmarks/README.md)
