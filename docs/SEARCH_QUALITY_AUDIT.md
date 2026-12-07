# Search quality audit: baseline findings

## Current ranking path

The plugin currently ranks candidates using six DSP feature distances: energy-band ratios, duration, crest factor, zero-crossing rate, attack time, and tail energy. A category mismatch adds a soft penalty. The result score is an exponential transform of the final distance and is explicitly not a probability.

The CLAP session is intentionally disabled in the current plugin build. The library manager constructs the engine with `initializeEnvironment=false`, so the current search path does not use CLAP embeddings. The ONNX runtime DLL being present in the bundle does not mean CLAP participates in ranking.

## Confirmed normalization defect

The three band ratios form an energy distribution. The sum of absolute differences between two such distributions ranges from 0 to 2. The current ranking formula used that raw sum alongside other component distances capped at 1. This gives the band component up to twice its declared relative influence.

This iteration normalizes the band distance by dividing its L1 distance by 2. Existing component weights are deliberately unchanged. A dependency-free unit test protects the [0, 1] range and the configured weights.

## What this does not claim

This correction makes the component scales consistent; it does not prove that the ranking is perceptually better for every sample type. No labelled reference-to-candidate benchmark dataset is currently committed in the repository. The four Kick listening tests discussed during development are useful qualitative cases, but their WAV files and verified relevance labels are not part of this branch.

## Next validation

1. Run the new unit test and the Windows VST3 CI build.
2. Compare the same four reference Kick tests against the previous build using identical libraries.
3. Record the top results and subjective notes about attack, body, and tail.
4. Only then consider changing weights or activating CLAP in a separately measured experiment.
