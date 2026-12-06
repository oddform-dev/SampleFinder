# SampleFinder

Local-first Windows x64 VST3 plugin for finding one-shot samples by audio similarity.

## Current development state

The active development branch is `data/oneshot-test-subset`. It contains the current plugin source, SQLite library index, DSP-based search, and staged CLAP/ONNX integration work.

**Important:** CLAP is not yet a validated production search path. The current branch contains the CLAP engine and integration scaffolding, but runtime initialization was deliberately staged after earlier host crashes. Treat CLAP integration as experimental until the full VST3 path passes CI and FL Studio acceptance tests.

The `main` branch is an earlier baseline. `feature/audio-engine` contains the separate audio-engine POC and benchmark tooling. These branches are not identical; see the active branch before reviewing code.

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
