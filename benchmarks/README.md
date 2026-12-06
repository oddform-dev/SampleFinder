# Benchmark reports

Upload categorized mixed-benchmark CSV files here so GitHub Actions can evaluate retrieval quality.

## SIIK Sounds Fragments II

1. Open this folder in the GitHub web interface.
2. Create the folder `benchmarks/siik/` if it does not exist.
3. Upload the generated `siik_mixed_report.csv` into that folder.
4. Commit the upload to the `feature/audio-engine` branch.

The expected file path is:

`benchmarks/siik/siik_mixed_report.csv`

The **Benchmark Analysis** workflow will run automatically after the CSV is committed. It also runs the analyzer's unit tests, publishes a readable report in the Actions run summary, and uploads JSON, Markdown, and text reports as an artifact.

The analyzer uses the immediate parent folder of each audio file as its category label by default. Keep the original category folders represented in the paths stored in the CSV. If the category is higher in the folder tree, run the workflow manually and set `label_depth` accordingly.

No benchmark audio files are required in the repository. Only the CSV report is needed.
