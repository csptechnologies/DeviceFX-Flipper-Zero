import unittest
from ctypes import CDLL, c_char, c_char_p, c_int, c_size_t
from pathlib import Path
import subprocess
import tempfile


class PayloadTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root = Path(__file__).resolve().parents[1]
        cls.temp_dir = tempfile.TemporaryDirectory()
        library = Path(cls.temp_dir.name) / "libdevicefx_payload.so"
        subprocess.run(
            ["cc", "-shared", "-fPIC", "-o", str(library), str(root / "devicefx_payload.c")],
            check=True,
        )
        cls.lib = CDLL(str(library))

    @classmethod
    def tearDownClass(cls):
        cls.temp_dir.cleanup()
        cls.lib.devicefx_normalize_mac.argtypes = [c_char_p, c_char_p, c_size_t]
        cls.lib.devicefx_normalize_mac.restype = c_int
        cls.lib.devicefx_validate_activation_code.argtypes = [c_char_p]
        cls.lib.devicefx_validate_activation_code.restype = c_int
        cls.lib.devicefx_build_text_payload.argtypes = [
            c_char_p,
            c_size_t,
            c_int,
            c_char_p,
            c_char_p,
            c_char_p,
            c_char_p,
            c_char_p,
        ]
        cls.lib.devicefx_build_text_payload.restype = c_int

    def test_normalizes_mac(self):
        output = (c_char * 13)()
        result = self.lib.devicefx_normalize_mac(
            b"0c:d5-d3:9e:A1:b2", output, 13
        )
        self.assertTrue(result)
        self.assertEqual(output.value, b"0CD5D39EA1B2")

    def test_rejects_invalid_activation_code(self):
        self.assertFalse(self.lib.devicefx_validate_activation_code(b"1234"))
        self.assertFalse(
            self.lib.devicefx_validate_activation_code(b"12A4567890123456")
        )

    def test_accepts_activation_code(self):
        self.assertTrue(
            self.lib.devicefx_validate_activation_code(b"1234567890123456")
        )
        self.assertTrue(self.lib.devicefx_validate_activation_code(b"#123456"))

    def test_builds_text_payload_and_wifi_keys(self):
        output = (c_char * 512)()
        result = self.lib.devicefx_build_text_payload(
            output,
            512,
            3,
            b"0CD5D39EA1B2",
            b"1234567890123456",
            b"Corp-Network",
            None,
            None,
        )
        self.assertTrue(result)
        text = output.value.decode("ascii")
        self.assertIn("mac:0CD5D39EA1B2", text)
        self.assertIn("onboardingMethod:3", text)
        self.assertIn("onboardingDetail:1234567890123456", text)
        self.assertIn("Network_Name_1_:Corp-Network", text)
        self.assertIn("Security_Mode_1_:Auto", text)
        self.assertIn("Frequency_Band_1_:Auto", text)


if __name__ == "__main__":
    unittest.main()
