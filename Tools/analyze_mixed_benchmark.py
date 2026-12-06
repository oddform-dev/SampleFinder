#!/usr/bin/env python3
"""Evaluate a mixed-benchmark CSV using folder names as optional ground truth."""
from __future__ import annotations

import argparse
import csv
import json
import sys
from collections import Counter, defaultdict
from pathlib import PurePosixPath, PureWindowsPath
from typing import Iterable

REQUIRED_COLUMNS = {"reference", "rank", "candidate", "cosine_similarity"}
DEFAULT_K = (1, 3, 5, 10)


def folder_label(path: str, depth: int = 1) -> str:
    """Return the folder label depth levels above a file path."""
    parsed = PureWindowsPath(path) if "\\" in path else PurePosixPath(path)
    parents = parsed.parents
    if depth < 1 or len(parents) < depth:
        raise ValueError(f"Cannot infer label at folder depth {depth}: {path}")
    label = parents[depth - 1].name.strip()
    if not label:
        raise ValueError(f"Empty folder label for path: {path}")
    return label


def load_rows(csv_path: str) -> list[dict[str, str]]:
    with open(csv_path, "r", encoding="utf-8-sig", newline="") as handle:
        reader = csv.DictReader(handle)
        missing = REQUIRED_COLUMNS.difference(reader.fieldnames or [])
        if missing:
            raise ValueError("CSV is missing required columns: " + ", ".join(sorted(missing)))
        rows = list(reader)
    if not rows:
        raise ValueError("CSV contains no benchmark rows.")
    return rows


def analyze(rows: Iterable[dict[str, str]], label_depth: int = 1) -> dict:
    grouped: dict[str, list[dict]] = defaultdict(list)
    labels: dict[str, str] = {}
    candidate_labels: set[str] = set()

    for row in rows:
        reference = row["reference"].strip()
        candidate = row["candidate"].strip()
        if not reference or not candidate:
            raise ValueError("CSV contains an empty reference or candidate path.")
        try:
            rank = int(row["rank"])
            score = float(row["cosine_similarity"])
        except (TypeError, ValueError) as error:
            raise ValueError(f"Invalid rank or cosine_similarity for {reference}") from error
        if rank < 1:
            raise ValueError(f"Rank must be >= 1 for {reference}")
        ref_label = folder_label(reference, label_depth)
        candidate_label = folder_label(candidate, label_depth)
        if reference in labels and labels[reference] != ref_label:
            raise ValueError(f"Reference appears under multiple labels: {reference}")
        labels[reference] = ref_label
        candidate_labels.add(candidate_label)
        grouped[reference].append({
            "rank": rank,
            "candidate": candidate,
            "candidate_label": candidate_label,
            "score": score,
        })

    all_labels = sorted(set(labels.values()) | candidate_labels)
    if len(all_labels) < 2:
        raise ValueError(
            "Only one folder label was found. A flat unlabeled folder cannot be "
            "evaluated for category accuracy. Use the original categorized folder "
            "tree or pass --label-depth for the correct category level."
        )

    for reference, results in grouped.items():
        results.sort(key=lambda item: item["rank"])
        ranks = [item["rank"] for item in results]
        if len(ranks) != len(set(ranks)):
            raise ValueError(f"Duplicate rank for reference: {reference}")

    total = len(grouped)
    top1_correct = 0
    per_class = Counter()
    per_class_correct = Counter()
    confusion = {label: Counter() for label in all_labels}
    metric_counts = {k: 0.0 for k in DEFAULT_K}
    hit_counts = {k: 0 for k in DEFAULT_K}

    for reference, results in grouped.items():
        ref_label = labels[reference]
        per_class[ref_label] += 1
        if results[0]["candidate_label"] == ref_label:
            top1_correct += 1
            per_class_correct[ref_label] += 1
        confusion[ref_label][results[0]["candidate_label"]] += 1

        for k in DEFAULT_K:
            top = results[:k]
            correct = sum(item["candidate_label"] == ref_label for item in top)
            metric_counts[k] += correct / len(top)
            hit_counts[k] += int(correct > 0)

    per_class_accuracy = {
        label: {
            "references": per_class[label],
            "top1_accuracy": per_class_correct[label] / per_class[label],
        }
        for label in sorted(per_class)
    }
    return {
        "references": total,
        "labels": all_labels,
        "top1_accuracy": top1_correct / total,
        "precision_at_k": {str(k): metric_counts[k] / total for k in DEFAULT_K},
        "hit_rate_at_k": {str(k): hit_counts[k] / total for k in DEFAULT_K},
        "macro_top1_accuracy": (
            sum(item["top1_accuracy"] for item in per_class_accuracy.values())
            / len(per_class_accuracy)
        ),
        "per_class": per_class_accuracy,
        "top1_confusion": {
            label: {candidate: confusion[label][candidate] for candidate in all_labels}
            for label in all_labels
        },
    }


def print_report(report: dict) -> None:
    print("LABELED MIXED-BENCHMARK EVALUATION")
    print(f"References: {report['references']}")
    print(f"Folder labels: {', '.join(report['labels'])}")
    print(f"Top-1 accuracy: {report['top1_accuracy']:.2%}")
    print(f"Macro Top-1 accuracy: {report['macro_top1_accuracy']:.2%}")
    for k in DEFAULT_K:
        print(
            f"Precision@{k}: {report['precision_at_k'][str(k)]:.2%} | "
            f"Hit Rate@{k}: {report['hit_rate_at_k'][str(k)]:.2%}"
        )
    print("\nTop-1 accuracy by class:")
    for label, metrics in report["per_class"].items():
        print(
            f"  {label}: {metrics['top1_accuracy']:.2%} "
            f"({metrics['references']} references)"
        )
    print("\nTop-1 confusion matrix (rows=true, columns=predicted):")
    labels = report["labels"]
    print("  " + " | ".join(labels))
    for label in labels:
        values = [str(report["top1_confusion"][label][candidate]) for candidate in labels]
        print(f"  {label}: " + " | ".join(values))


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Evaluate a mixed benchmark CSV using category folder names as labels."
    )
    parser.add_argument("csv", help="CSV created by --clap-mixed-benchmark")
    parser.add_argument(
        "--label-depth", type=int, default=1,
        help="Folder depth used as the category label (1=immediate parent, default: 1)",
    )
    parser.add_argument("--json", dest="json_path", help="Optional path for machine-readable JSON")
    args = parser.parse_args()

    try:
        report = analyze(load_rows(args.csv), args.label_depth)
        print_report(report)
        if args.json_path:
            with open(args.json_path, "w", encoding="utf-8", newline="\n") as handle:
                json.dump(report, handle, ensure_ascii=False, indent=2)
                handle.write("\n")
        return 0
    except (OSError, ValueError) as error:
        print(f"Evaluation failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
