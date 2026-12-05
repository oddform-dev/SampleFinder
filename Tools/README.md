# SampleFinder Audio Engine POC

This isolated proof of concept validates that the official ONNX Runtime Windows x64 package can be downloaded, linked, loaded, and initialized by a native C++ executable using the same GitHub Actions toolchain as the VST3.

## Current scope

- ONNX Runtime 1.22.0, CPU execution provider.
- Native C++17 API.
- Runtime/environment and session-options initialization smoke test.
- No changes to the production plugin, SQLite schema, library index, or current search algorithm.
- No model weights are bundled or downloaded in this first stage.

## Next gate

After the runtime smoke test passes, select and license-audit a specific audio embedding model, verify its input/output contract and preprocessing, then add a real WAV-to-embedding test before integrating inference into indexing.

The smoke test is infrastructure validation only. It does not yet produce audio embeddings or improve search quality.
