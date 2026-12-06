import unittest

from analyze_mixed_benchmark import analyze, folder_label


class MixedBenchmarkAnalyzerTests(unittest.TestCase):
    def setUp(self):
        self.rows = [
            {"reference": r"C:\Library\Kicks\kick-a.wav", "rank": "1",
             "candidate": r"C:\Library\Kicks\kick-b.wav", "cosine_similarity": "0.91"},
            {"reference": r"C:\Library\Kicks\kick-a.wav", "rank": "2",
             "candidate": r"C:\Library\Snares\snare-a.wav", "cosine_similarity": "0.82"},
            {"reference": r"C:\Library\Kicks\kick-a.wav", "rank": "3",
             "candidate": r"C:\Library\Kicks\kick-c.wav", "cosine_similarity": "0.78"},
            {"reference": r"C:\Library\Snares\snare-a.wav", "rank": "1",
             "candidate": r"C:\Library\Kicks\kick-a.wav", "cosine_similarity": "0.93"},
            {"reference": r"C:\Library\Snares\snare-a.wav", "rank": "2",
             "candidate": r"C:\Library\Snares\snare-b.wav", "cosine_similarity": "0.88"},
            {"reference": r"C:\Library\Snares\snare-a.wav", "rank": "3",
             "candidate": r"C:\Library\Snares\snare-c.wav", "cosine_similarity": "0.81"},
        ]

    def test_windows_and_posix_folder_labels(self):
        self.assertEqual(folder_label(r"C:\Library\Kicks\kick.wav"), "Kicks")
        self.assertEqual(folder_label("/library/Snares/snare.wav"), "Snares")
        self.assertEqual(folder_label(r"C:\Library\Pack\Kicks\kick.wav", 2), "Pack")

    def test_metrics(self):
        report = analyze(self.rows)
        self.assertEqual(report["references"], 2)
        self.assertAlmostEqual(report["top1_accuracy"], 0.5)
        self.assertAlmostEqual(report["precision_at_k"]["3"], 2.0 / 3.0)
        self.assertAlmostEqual(report["hit_rate_at_k"]["3"], 1.0)
        self.assertEqual(report["top1_confusion"]["Kicks"]["Kicks"], 1)
        self.assertEqual(report["top1_confusion"]["Snares"]["Kicks"], 1)

    def test_flat_folder_is_not_misreported_as_accuracy(self):
        rows = [
            {"reference": r"C:\Flat\a.wav", "rank": "1",
             "candidate": r"C:\Flat\b.wav", "cosine_similarity": "0.9"},
            {"reference": r"C:\Flat\b.wav", "rank": "1",
             "candidate": r"C:\Flat\a.wav", "cosine_similarity": "0.9"},
        ]
        with self.assertRaisesRegex(ValueError, "Only one folder label"):
            analyze(rows)


if __name__ == "__main__":
    unittest.main()
