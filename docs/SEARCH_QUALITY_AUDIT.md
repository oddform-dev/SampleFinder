# Production Search Quality Audit

**Baseline commit:** `782d358a3268513167b3f4b2e7af322005581935`  
**Branch:** `experiment/search-quality-diagnostics`  
**Scope:** production VST3 DSP search only

## Verified implementation

The production search currently computes candidate distance from:

- low, mid and high energy ratios;
- log-scaled full-file duration;
- crest factor;
- zero-crossing rate;
- attack-time estimate;
- tail-energy estimate;
- a soft category mismatch penalty.

The Exact Match and Similar Vibe modes use different weights. The final UI score is an exponential mapping of the distance and is explicitly not a probability.

CLAP is **not active** in the production search path on this baseline. The plugin constructs its CLAP engine with session initialization disabled. The separate audio-engine POC and its benchmark reports must be evaluated independently.

## Feature extraction caveats

- Analysis uses a mono downmix and the first 2 seconds of audio.
- Attack is currently estimated from 5 ms RMS windows as the first window reaching 90% of the peak window. This is not a full transient-shape descriptor.
- Tail energy is estimated from a late portion of that same analysis window. It does not describe the complete decay curve.
- The frequency descriptor is three broad energy bands produced by simple one-pole filtering. It is not a detailed spectral envelope.
- The category penalty is derived partly from folder/file text. It can affect ranking even when folder labels are imperfect.
- The weighted feature distances have different natural ranges. Their relative contribution must be measured before changing weights.

These are audit findings and hypotheses for evaluation, not proof that any one feature is responsible for a specific bad result.

## Benchmark separation

There are currently three distinct evidence types:

1. **Production VST3 DSP search:** the ranking users hear in FL Studio.
2. **CLAP audio-engine POC:** isolated embedding/nearest-neighbour experiments.
3. **Human listening judgments:** whether candidates sound similar in attack, body, pitch, texture and tail.

Do not combine their scores or describe POC metrics as production plugin accuracy.

## Next implementation steps

1. Add per-candidate search diagnostics: raw feature values, per-feature distances, category penalty, final distance, final score, and analysis/schema versions.
2. Add deterministic tests for component ranges, ordering and score monotonicity.
3. Capture a frozen production baseline on a small, reproducible labelled set.
4. Re-run the four existing kick references through the current VST3 and compare candidates using listening judgments. Existing notes are qualitative only; do not infer missing numeric labels.
5. Change feature extraction or weights only after the diagnostics show where ranking errors originate.

## Acceptance gate

A ranking change is accepted only when the same frozen production benchmark shows measurable improvement and the FL Studio host test passes. No UI redesign, CLAP activation or PR merge is included in this iteration.
