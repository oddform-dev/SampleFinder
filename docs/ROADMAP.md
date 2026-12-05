# Roadmap

## Phase 0 — Repository and build foundation
- [x] Define product scope and constraints.
- [x] Define high-level architecture and compact-index principles.
- [ ] Add minimal JUCE VST3 project.
- [ ] Add Windows GitHub Actions build and artifact packaging.
- [ ] Confirm first artifact loads in FL Studio.

## Phase 1 — Library/index
- [ ] Manage user-selected roots.
- [ ] Enumerate and decode supported audio files.
- [ ] Extract deterministic descriptors.
- [ ] Persist compact SQLite index.
- [ ] Incremental rescans and stale-file reconciliation.
- [ ] Test 100k-file scale and index size.

## Phase 2 — Search MVP
- [ ] Reference loading.
- [ ] Exact Match baseline.
- [ ] Similar Vibe baseline.
- [ ] Optional category filtering.
- [ ] Deterministic top-K ranking.
- [ ] Retrieval-quality benchmark set.

## Phase 3 — DAW workflow
- [ ] In-plugin audition.
- [ ] Drag-and-drop source audio into FL Studio.
- [ ] Results sorting/filtering.
- [ ] Progress and cancellation.
- [ ] Plugin/editor lifecycle tests.

## Phase 4 — Quality and scale
- [ ] Tune ranking against real references.
- [ ] Duplicate detection.
- [ ] Optimize database size and query latency.
- [ ] Profile CPU, memory and scan throughput.
- [ ] Large-library and failure-recovery tests.

A milestone is not complete just because it compiles. Require automated tests and manual host acceptance where applicable.