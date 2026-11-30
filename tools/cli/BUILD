load("@rules_cc//cc:cc_binary.bzl", "cc_binary")
load("@rules_cc//cc:cc_test.bzl", "cc_test")

cc_binary(
    name = "tgcalls_cli",
    srcs = [
        "main.cpp",
        "group_mode.cpp",
        "group_mode.h",
        "group_participant.cpp",
        "group_participant.h",
        "group_churn_mode.cpp",
        "group_churn_mode.h",
        "fake_video_source.h",
        "fake_video_source.cpp",
        "fake_video_sink.h",
        "cli_audio.cpp",
        "cli_audio.h",
        "impaired_network.cpp",
        "impaired_network.h",
        "media_impairment.cpp",
        "media_impairment.h",
        "quality_report.cpp",
        "quality_report.h",
    ],
    copts = [
        "-I{}/tgcalls/tgcalls".format("submodules/TgVoipWebrtc"),
        "-Ithird-party/webrtc/webrtc",
        "-Ithird-party/webrtc/dependencies",
        "-Ithird-party/webrtc/absl",
        "-Ithird-party/libyuv",
        "-DRTC_ENABLE_VP9",
        "-DNDEBUG",
        "-std=c++17",
        "-w",
    ] + select({
        "@platforms//os:linux": ["-DWEBRTC_LINUX", "-DWEBRTC_POSIX"],
        "//conditions:default": ["-DWEBRTC_MAC", "-DWEBRTC_POSIX"],
    }),
    linkopts = select({
        "@platforms//os:linux": ["-lpthread", "-lm", "-ldl"],
        "//conditions:default": ["-framework", "CoreFoundation", "-framework", "Security"],
    }),
    deps = [
        "//submodules/TgVoipWebrtc:tgcalls_core",
        "//submodules/TgVoipWebrtc/tgcalls/tools/go_sfu",
    ],
    data = [
        "//submodules/TgVoipWebrtc:reference_core_wasm",
        "//submodules/TgVoipWebrtc:variant_core_wasm",
    ],
)

# The testbench's pure units (impairment model, quality-report parser); the same sources as
# tests/media_impairment/run.sh. json11 comes from tgcalls_core.
cc_test(
    name = "media_impairment_test",
    size = "small",
    srcs = [
        "media_impairment.cpp",
        "media_impairment.h",
        "quality_report.cpp",
        "quality_report.h",
        "media_impairment_test.cpp",
    ],
    copts = [
        "-I{}/tgcalls/tgcalls".format("submodules/TgVoipWebrtc"),
        "-I{}/tgcalls/tools/cli".format("submodules/TgVoipWebrtc"),
        "-std=c++17",
    ],
    deps = [
        "//submodules/TgVoipWebrtc:tgcalls_core",
    ],
)
