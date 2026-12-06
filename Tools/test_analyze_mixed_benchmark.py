import unittest

from analyze_mixed_benchmark import analyze, folder_label


class MixedBenchmarkAnalyzerTests(unittest.TestCase):
    def setUp(self):
        self.rows = [
            {"reference": r"C:\\Library\\Kicks\\kick-a.wav", "rank": "1",
             "candidate": r"C:\\Library\\Kicks\\kick-b.wav", "cosine_similarity": "0.91"},
            {"reference": r"C:\\Library\\Kicks\\kick-a.wav", "rank": "2",
             "candidate": r"C:\\Library\\Snares\\snare-a.wav", "cosine_similarity": "0.82"},
            {"reference": r"C:\\Library\\Kicks\\kick-a.wav", "rank": "3",
             "candidate": r"C:\\Library\\Kicks\\kick-c.wav", "cosine_similarity": "0.78"},
            {"reference": r"C:\\Library\\Snares\\snare-a.wav", "rank": "1",
             "candidate": r"C:\\Library\\Kicks\\kick-a.wav", "cosine_similarity": "0.93"},
            {"reference": r"C:\\Library\\Snares\\snare-a.wav", "rank": "2",
             "candidate": r"C:\\Library\\Snares\\snare-b.wav", "cosine_similarity": "0.88"},
            {"reference": r"C:\\Library\\Snares\\snare-a.wav", "rank": "3",
             "candidate": r"C:\\Library\\Snares\\snare-c.wav", "cosine_similarity": "0.81"},
        ]

    def test_windows_and_posix_folder_labels(self):
        self.assertEqual(folder_label(r"C:\\Library\\Kicks\\kick.wav"), "Kicks")
        self.assertEqual(folder_label("/library/Snares/snare.wav"), "Snares")
        self.assertEqual(folder_label(r"C:\\Library\\Pack\\Kicks\\kick.wav", 2), "Pack")

    def test_existing_metrics(self):
        report = analyze(self.rows)
        self.assertEqual(report["references"], 2)
        self.assertAlmostEqual(report["top1_accuracy"], 0.5)
        self.assertAlmostEqual(report["precision_at_k"]["3"], 2.0 / 3.0)
        self.assertAlmostEqual(report["hit_rate_at_k"]["3"], 1.0)
        self.assertEqual(report["top1_confusion"]["Kicks"]["Kicks"], 1)
        self.assertEqual(report["top1_confusion"]["Snares"]["Kicks"], 1)

    def test_within_category_ranking_metrics(self):
        report = analyze(self.rows)
        kicks = report["per_class"]["Kicks"]
        snares = report["per_class"]["Snares"]

        self.assertAlmostEqual(kicks["mrr_at_10"], 1.0)
        self.assertAlmostEqual(snares["mrr_at_10"], 0.5)
        self.assertEqual(kicks["mean_first_match_rank_at_10"], 1.0)
        self.assertEqual(snares["mean_first_match_rank_at_10"], 2.0)
        self.assertEqual(kicks["first_match_rank_distribution"], {"1": 1})
        self.assertEqual(snares["first_match_rank_distribution"], {"2": 1})
        self.assertAlmostEqual(kicks["hit_rate_at_k"]["3"], 1.0)
        self.assertAlmostEqual(snares["precision_at_k"]["3"], 2.0 / 3.0)

    def test_missing_same_category_match_is_not_given_fake_rank(self):
        rows = [
            {"reference": r"C:\\Library\\Kicks\\kick-a.wav", "rank": "1",
             "candidate": r"C:\\Library\\Snares\\snare-a.wav", "cosine_similarity": "0.9"},
            {"reference": r"C:\\Library\\Snares\\snare-a.wav", "rank": "1",
             "candidate": r"C:\\Library\\Kicks\\kick-a.wav", "cosine_similarity": "0.9"},
        ]
        report = analyze(rows)
        self.assertEqual(report["per_class"]["Kicks"]["mrr_at_10"], 0.0)
        self.assertIsNone(report["per_class"]["Kicks"]["mean_first_match_rank_at_10"])
        self.assertEqual(report["per_class"]["Kicks"]["first_match_found_at_10"], 0)

    def test_flat_folder_is_not_misreported_as_accuracy(self):
        rows = [
            {"reference": r"C:\\Flat\\a.wav", "rank": "1",
             "candidate": r"C:\\Flat\\b.wav", "cosine_similarity": "0.9"},
            {"reference": r"C:\\Flat\\b.wav", "rank": "1",
             "candidate": r"C:\\Flat\\a.wav", "cosine_similarity": "0.9"},
        ]
        with self.assertRaisesRegex(ValueError, "Only one folder label"):
            analyze(rows)


if __name__ == "__main__":
    unittest.main()
