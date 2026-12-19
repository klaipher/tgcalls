"""Source guards for macOS screen capture (pure Python, no build).

The Mac WebRTC library is built for the app's deployment target (macOS 26). CGDisplayStream,
CGWindowListCreateImage and CGDisplayCreateImage are obsoleted in macOS 15, so nothing that tgcalls compiles for the Mac
may call them, and the legacy webrtc capturer path must not come back.

Run: python3 -I -m unittest discover -s tests/source_guards   (from the tgcalls repository root)
"""
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
OBSOLETED = re.compile(r"\b(CGDisplayStreamCreate\w*|CGDisplayStream\w*|CGWindowListCreateImage\w*|CGDisplayCreateImage\w*)\b")
DARWIN_DIRS = [ROOT / "tgcalls" / "platform" / "darwin", ROOT / "tgcalls" / "desktop_capturer", ROOT / "macos"]
SUFFIXES = {".h", ".hpp", ".m", ".mm", ".c", ".cc", ".cpp"}


def sources():
    for directory in DARWIN_DIRS:
        if not directory.exists():
            continue
        for path in sorted(directory.rglob("*")):
            if path.suffix in SUFFIXES and path.is_file():
                yield path


def code_lines(path):
    """Lines with // comments removed (a mention in a comment is not a call)."""
    for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        yield number, line.split("//", 1)[0]


class LegacyCaptureGuards(unittest.TestCase):
    def test_no_obsoleted_capture_api_in_darwin_sources(self):
        hits = []
        for path in sources():
            for number, line in code_lines(path):
                if OBSOLETED.search(line):
                    hits.append(f"{path.relative_to(ROOT)}:{number}: {line.strip()}")
        self.assertEqual(hits, [], "obsoleted capture API in tgcalls Mac sources:\n" + "\n".join(hits))

    def test_sharing_capturer_has_no_legacy_renderer(self):
        text = (ROOT / "tgcalls/platform/darwin/DesktopSharingCapturer.mm").read_text(encoding="utf-8")
        self.assertNotIn("screen_capturer_mac.h", text)
        self.assertNotIn("DesktopCaptureSourceHelper", text)
        self.assertNotIn("renderer.emplace", text)
        self.assertNotIn("[ScreenCaptureKitCapturer isEnabled]", text)

    def test_picker_helper_returns_before_it_creates_a_webrtc_capturer_on_the_mac(self):
        text = (ROOT / "tgcalls/desktop_capturer/DesktopCaptureSourceHelper.cpp").read_text(encoding="utf-8")
        screenshot = text.index("CreateScreenshotThumbnailCapturer(source, data)")
        stream = text.index("CreateStreamThumbnail(")
        generic = text.index("CreateGenericCapturer(options)")
        early_return = text.index("#endif // WEBRTC_MAC", screenshot)
        self.assertLess(stream, screenshot)
        self.assertLess(screenshot, early_return)
        self.assertLess(early_return, generic)
        self.assertIn("return;", text[screenshot:early_return])

    def test_manager_lists_sources_without_a_webrtc_capturer_on_the_mac(self):
        text = (ROOT / "tgcalls/desktop_capturer/DesktopCaptureSourceManager.cpp").read_text(encoding="utf-8")
        self.assertIn("ListMacDesktopSources", text)

    def test_keys_are_not_read_any_more(self):
        text = (ROOT / "tgcalls/platform/darwin/ScreenCaptureKitCapturer.mm").read_text(encoding="utf-8")
        self.assertNotIn("boolForKey", text)


if __name__ == "__main__":
    unittest.main()


class ThumbnailerCallbackGuards(unittest.TestCase):
    def test_stream_thumbnail_guards_every_callback_with_cancelled(self):
        text = (ROOT / "tgcalls" / "platform" / "darwin" / "ScreenCaptureKitThumbnailer.mm").read_text(encoding="utf-8")
        for setter in ("setOnFatalError", "setOnPause"):
            call = re.search(r"\[_capturer " + setter + r":(.*?)\];", text, re.S)
            self.assertIsNotNone(call, setter)
            self.assertIn("cancelled", call.group(1), setter + " must not run after the preview is destroyed")
