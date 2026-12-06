# Roadmap

This roadmap describes the current implementation state on `data/oneshot-test-subset`. A checked item means the capability exists in code; it does not imply that every edge case or quality target has passed acceptance testing.

## Implemented foundation

- [x] JUCE/CMake Windows x64 VST3 project.
- [x] GitHub Actions build and VST3 artifact packaging.
- [x] Plugin UI and FL Studio host loading in staged builds.
- [x] User-selected library scanning and SQLite-backed local index.
- [x] DSP feature extraction and Exact Match / Similar Vibe search paths.
- [x] Separate CLAP/ONNX audio-engine POC with WAV preprocessing, embeddings and benchmark tooling.
- [x] Mixed-library benchmark report analyzer and automated tests.

## Current stabilization work

- [ ] Restore and verify reliable DSP search results on the active branch.
- [ ] Confirm result list/status behaviour without resizing the plugin window.
- [ ] Preserve search results across editor close/reopen while the plugin instance remains loaded.
- [ ] Establish a single documented known-good VST3 build, tied to an exact commit SHA.
- [ ] Verify category fallback and ranking against a labelled reference set.
- [ ] Re-run CI and FL Studio acceptance tests after each relevant change.

## CLAP integration gate

- [x] CLAP encoder POC inference and WAV frontend validated separately.
- [x] ONNX Runtime packaging and staged DLL-loading diagnostics added to the plugin branch.
- [ ] Resolve the host crash associated with later ONNX Runtime initialization.
- [ ] Enable model/session initialization only after the isolated host test passes.
- [ ] Add and validate CLAP embeddings in the production SQLite index.
- [ ] Compare CLAP-only and hybrid DSP/CLAP ranking on a representative labelled dataset.

## Later product work

- [ ] Finalize compact SEARCH / LIBRARY interface.
- [ ] Improve filtering, sorting, audition and drag-and-drop workflow.
- [ ] Test large-library scan speed, database size and recovery behaviour.
- [ ] Add duplicate detection and robust incremental rescan handling.
- [ ] Profile CPU and memory use in FL Studio.

A successful compile is only a build check. A milestone is complete only after automated tests and the relevant manual host acceptance checks pass.
