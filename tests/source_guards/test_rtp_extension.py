from pathlib import Path
import unittest


class RtpExtensionTests(unittest.TestCase):
    def test_validate_before_building_the_extension(self):
        path = Path(__file__).resolve().parents[2] / "tgcalls/v2/Signaling.cpp"
        source = path.read_text()
        parser = source.split("RtpExtension_parse(", 1)[1].split("\n}", 1)[0]
        self.assertIn("parseExtensionId(id->second.number_value())", parser)
        self.assertNotIn("id->second.int_value()", parser)
        self.assertLess(parser.index("if (!extensionId)"), parser.index("webrtc::RtpExtension("))
        self.assertIn("RtpHeaderExtensionId::Create", source)
        self.assertIn("!parseExtensionId(1.5)", source)
