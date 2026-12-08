"""Tests for scripts/gen_tls_errors.py (the TLS error table in docs/DEBUGGING.md)."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_tls_errors as g  # noqa: E402
from pathlib import Path

HEADER = """
/** Certificate verification failed, e.g. CRL, CA or signature check failed. */
#define MBEDTLS_ERR_X509_CERT_VERIFY_FAILED               -0x2700
/** Memory allocation failed */
#define MBEDTLS_ERR_SSL_ALLOC_FAILED                      -0x7F00
#define MBEDTLS_ERR_NET_CONN_RESET                        -0x0050
#define MBEDTLS_SSL_MAX_CONTENT_LEN 16384
"""


class GenTlsErrors(unittest.TestCase):
    def test_codes_with_and_without_comment(self):
        rows = g.codes(HEADER)
        verify = "Certificate verification failed, e.g. CRL, CA or signature check failed."
        self.assertIn((0x2700, "X509_CERT_VERIFY_FAILED", verify), rows)
        self.assertIn((0x7F00, "SSL_ALLOC_FAILED", "Memory allocation failed"), rows)
        self.assertIn((0x0050, "NET_CONN_RESET", ""), rows)  # no comment: an empty meaning, not the previous one
        self.assertEqual(3, len(rows))  # other defines are no error codes

    def test_trailing_comments_and_group_headings(self):
        # lms.h writes the meaning after the define; pkcs7.h opens a group with a \\name comment (review 2026-12-06:
        # every meaning was shifted to the next code).
        text = """
/**
 * \\name PKCS #7 Module Error codes
 * \\{
 */
#define MBEDTLS_ERR_PKCS7_INVALID_FORMAT   -0x5300  /**< The format is invalid, e.g. different type expected. */
#define MBEDTLS_ERR_PKCS7_FEATURE_UNAVAILABLE -0x5380 /**< Unavailable feature, e.g. anything other than signed data. */
#define MBEDTLS_ERR_LMS_BAD_INPUT_DATA   -0x0011 /**< Bad data has been input to an LMS function */
/** A leading one */
#define MBEDTLS_ERR_X_LEAD -0x0021
"""
        rows = {name: doc for _, name, doc in g.codes(text)}
        self.assertEqual("The format is invalid, e.g. different type expected.", rows["PKCS7_INVALID_FORMAT"])
        unavailable = "Unavailable feature, e.g. anything other than signed data."
        self.assertEqual(unavailable, rows["PKCS7_FEATURE_UNAVAILABLE"])
        self.assertEqual("Bad data has been input to an LMS function", rows["LMS_BAD_INPUT_DATA"])
        self.assertEqual("A leading one", rows["X_LEAD"])

    def test_table_sorted_four_digits(self):
        t = g.table(g.codes(HEADER)).splitlines()
        self.assertTrue(t[2].startswith("| -0x0050 | NET_CONN_RESET |"))
        self.assertTrue(t[-1].startswith("| -0x7F00 | SSL_ALLOC_FAILED |"))

    def test_run_writes_then_checks(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "docs"))
            os.makedirs(os.path.join(d, "inc"))
            with open(os.path.join(d, "inc", "x509.h"), "w") as f:
                f.write(HEADER)
            doc = os.path.join(d, g.DOC)
            with open(doc, "w") as f:
                f.write(f"intro\n{g.BEGIN}\nold\n{g.END}\noutro\n")
            hdr = os.path.join(d, "inc")
            self.assertTrue(g.run(d, check=True, headers=hdr))  # out of date
            self.assertEqual([], g.run(d, headers=hdr))
            self.assertEqual([], g.run(d, check=True, headers=hdr))
            text = Path(doc).read_text()
            self.assertIn("| -0x2700 | X509_CERT_VERIFY_FAILED |", text)
            self.assertTrue(text.startswith("intro\n") and text.endswith("outro\n"))

    def test_missing_markers(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "docs"))
            os.makedirs(os.path.join(d, "inc"))
            with open(os.path.join(d, "inc", "x.h"), "w") as f:
                f.write(HEADER)
            with open(os.path.join(d, g.DOC), "w") as f:
                f.write("no markers\n")
            self.assertTrue(g.run(d, headers=os.path.join(d, "inc")))


if __name__ == "__main__":
    unittest.main()
