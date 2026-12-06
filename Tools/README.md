# SampleFinder Audio Engine POC

Isolated Windows x64 proof of concept for native ONNX Runtime inference.

## Runtime test

The deterministic sigmoid test validates the ONNX Runtime C++ integration.

## CLAP audio encoder test

The workflow downloads the LAION CLAP HTSAT audio encoder ONNX export from:
https://huggingface.co/icybawss/clap-htsat-unfused-audio-encoder-onnx

The model card documents:
- Input: precomputed log-mel features, float32 [1, 1, 1001, 64]
- Output: 512-dimensional audio embedding, suitable for L2 normalization
- License: Apache-2.0
- The export contains the audio tower only; no text encoder.

The CI self-test runs a deterministic synthetic log-mel tensor through the real encoder and checks that the output contains 512 finite values and has a non-zero L2 norm.

## Run locally

After extracting the workflow artifact, run from PowerShell:

```powershell
.\samplefinder_engine_poc.exe --clap-self-test .\audio_encoder.onnx
```

A successful run ends with `CLAP ENCODER SELF-TEST: PASS`.

## Important limitations

This test proves that the downloaded CLAP encoder executes in ONNX Runtime and returns a valid embedding-shaped vector. The input is synthetic log-mel data, not a WAV decoded and preprocessed from real audio. It does not yet validate the CLAP feature-extraction pipeline, one-shot ranking quality, or integration into the production VST3.

Next gate: implement and verify the exact waveform-to-log-mel preprocessing used by the original CLAP model, then run real WAV fixtures through the encoder and compare similarity behaviour.
