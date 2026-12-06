# SampleFinder Audio Engine POC

This isolated proof of concept validates native ONNX Runtime inference on the Windows x64 toolchain used by the SampleFinder CI build.

## Current scope

- ONNX Runtime 1.22.0, CPU execution provider.
- Native C++17 API.
- Loads a deterministic ONNX sigmoid test model and executes a real tensor inference.
- Checks output shape and numerical values for sigmoid(0) and sigmoid(1).
- Does not change the production plugin, SQLite schema, library index, or current search algorithm.

## Run locally

Extract the workflow artifact and run this from PowerShell in the extracted folder:

```powershell
.\samplefinder_engine_poc.exe --self-test .\sigmoid.onnx
```

A successful run ends with `SELF-TEST: PASS`.

## Important limitation

This is a real ONNX model inference test, but the sigmoid model is only a deterministic runtime test fixture. It is not an audio model, does not create audio embeddings, and does not improve sample search quality. The next engineering gate is selecting and license-auditing an audio embedding model, then implementing its exact audio preprocessing and WAV-to-embedding test.
