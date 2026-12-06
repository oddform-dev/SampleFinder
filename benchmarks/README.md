# Benchmark reports

This directory stores compact benchmark result files, not source audio libraries.

## SIIK Sounds Fragments II

The committed report is:

`benchmarks/siik/siik_mixed_report.csv`

The **Benchmark Analysis** GitHub Actions workflow runs the analyzer tests, evaluates the CSV and publishes readable JSON/Markdown/text outputs as a workflow artifact.

The analyzer uses the immediate parent folder of each audio file as its category label by default. Keep the original category folders represented in the paths stored in the CSV. If the category is higher in the folder tree, run the workflow manually and set `label_depth` accordingly.

No benchmark audio files are required in this repository. Do not commit sample packs or personal audio libraries; keep only the report needed for reproducible analysis.
