#!/usr/bin/env python3
"""Evaluate category retrieval and within-category ranking from a mixed benchmark CSV."""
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
RANK_CUTOFF = 10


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
    class_metric_sums = {
        label: {
            "precision": {k: 0.0 for k in DEFAULT_K},
            "hits": {k: 0 for k in DEFAULT_K},
            "mrr_at_10": 0.0,
            "first_match_rank_sum": 0.0,
            "first_match_count": 0,
            "top1_similarity_sum": 0.0,
        }
        for label in all_labels
    }
    rank_histogram = {label: Counter() for label in all_labels}

    for reference, results in grouped.items():
        ref_label = labels[reference]
        per_class[ref_label] += 1
        class_metrics = class_metric_sums[ref_label]

        top1 = results[0]
        if top1["candidate_label"] == ref_label:
            top1_correct += 1
            per_class_correct[ref_label] += 1
        confusion[ref_label][top1["candidate_label"]] += 1
        class_metrics["top1_similarity_sum"] += top1["score"]

        first_match = next(
            (item for item in results[:RANK_CUTOFF] if item["candidate_label"] == ref_label),
            None,
        )
        if first_match is not None:
            first_rank = first_match["rank"]
            class_metrics["mrr_at_10"] += 1.0 / first_rank
            class_metrics["first_match_rank_sum"] += first_rank
            class_metrics["first_match_count"] += 1
            rank_histogram[ref_label][str(first_rank)] += 1

        for k in DEFAULT_K:
            top = results[:k]
            correct = sum(item["candidate_label"] == ref_label for item in top)
            precision = correct / len(top)
            metric_counts[k] += precision
            hit_counts[k] += int(correct > 0)
            class_metrics["precision"][k] += precision
            class_metrics["hits"][k] += int(correct > 0)

    per_class_metrics = {}
    for label in sorted(per_class):
        count = per_class[label]
        metrics = class_metric_sums[label]
        per_class_metrics[label] = {
            "references": count,
            "top1_accuracy": per_class_correct[label] / count,
            "precision_at_k": {
                str(k): metrics["precision"][k] / count for k in DEFAULT_K
            },
            "hit_rate_at_k": {
                str(k): metrics["hits"][k] / count for k in DEFAULT_K
            },
            "mrr_at_10": metrics["mrr_at_10"] / count,
            "mean_first_match_rank_at_10": (
                metrics["first_match_rank_sum"] / metrics["first_match_count"]
                if metrics["first_match_count"] else None
            ),
            "first_match_found_at_10": metrics["first_match_count"],
            "mean_top1_similarity": metrics["top1_similarity_sum"] / count,
            "first_match_rank_distribution": {
                str(rank): rank_histogram[label][str(rank)]
                for rank in range(1, RANK_CUTOFF + 1)
                if rank_histogram[label][str(rank)]
            },
        }

    return {
        "references": total,
        "labels": all_labels,
        "top1_accuracy": top1_correct / total,
        "precision_at_k": {str(k): metric_counts[k] / total for k in DEFAULT_K},
        "hit_rate_at_k": {str(k): hit_counts[k] / total for k in DEFAULT_K},
        "macro_top1_accuracy": (
            sum(item["top1_accuracy"] for item in per_class_metrics.values())
            / len(per_class_metrics)
        ),
        "per_class": per_class_metrics,
        "top1_confusion": {
            label: {candidate: confusion[label][candidate] for candidate in all_labels}
            for label in all_labels
        },
        "ranking_scope": (
            "Metrics use only candidates present in the input CSV. "
            "MRR@10 and first-match rank are limited to the top 10 retrieved candidates."
        ),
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
    print("\nWithin-category retrieval by class:")
    for label, metrics in report["per_class"].items():
        mean_rank = metrics["mean_first_match_rank_at_10"]
        mean_rank_text = f"{mean_rank:.2f}" if mean_rank is not None else "not found"
        print(
            f"  {label}: Top-1 {metrics['top1_accuracy']:.2%}, "
            f"Hit@5 {metrics['hit_rate_at_k']['5']:.2%}, "
            f"MRR@10 {metrics['mrr_at_10']:.3f}, "
            f"first-match rank {mean_rank_text}"
        )
    print("\nTop-1 confusion matrix (rows=true, columns=predicted):")
    labels = report["labels"]
    print("  " + " | ".join(labels))
    for label in labels:
        values = [str(report["top1_confusion"][label][candidate]) for candidate in labels]
        print(f"  {label}: " + " | ".join(values))
    print("\nNOTE: ranking metrics describe category agreement, not subjective sound similarity.")
    print(report["ranking_scope"])


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Evaluate mixed benchmark category retrieval and within-category ranking."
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
