# SampleFinder Audio Engine POC

This directory contains an isolated proof of concept for CLAP audio embeddings using ONNX Runtime. It is separate from the production VST3 search path.

## What is covered

- Downloading the CLAP HTSAT audio-encoder ONNX model in GitHub Actions.
- Native ONNX Runtime inference.
- WAV decoding/preprocessing and conversion to the model's log-mel input.
- 512-dimensional audio embeddings and cosine-similarity search.
- Mixed-library benchmark generation and report analysis.

The encoder expects log-mel features with shape `[1, 1, 1001, 64]` and returns a 512-dimensional audio embedding. The model export contains the audio tower only, without the text encoder.

## Workflows

- `.github/workflows/audio-engine-poc.yml` builds and runs the isolated POC.
- `.github/workflows/benchmark-analysis.yml` analyzes committed benchmark CSV reports and runs analyzer tests.
- `.github/workflows/windows-vst3.yml` builds the plugin.

## Important boundary

Passing the POC does **not** prove that CLAP is stable inside the VST3 host. The plugin's CLAP initialization has been staged separately after host crashes during ONNX Runtime initialization. Do not treat the POC benchmark scores as production plugin search-quality results.

## Model source

The workflow downloads the CLAP HTSAT audio-encoder ONNX export from:

https://huggingface.co/icybawss/clap-htsat-unfused-audio-encoder-onnx

Check the model card and license before redistributing model files. The model itself is downloaded during CI and is not committed to this repository.
