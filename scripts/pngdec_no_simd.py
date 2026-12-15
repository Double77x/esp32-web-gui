# PNGdec ships ESP32-S3 SIMD assembly that needs esp-dsp internals which the
# Arduino core does not expose. Build the portable C version instead: skip
# the .S file and hide ARDUINO_ESP32S3_DEV from PNGdec's sources.
Import("env")


def _is_s3_define(d):
    name = d[0] if isinstance(d, (tuple, list)) else d
    return name == "ARDUINO_ESP32S3_DEV"


def skip_simd_asm(env, node):
    if "PNGdec" in node.get_path():
        return None
    return node


def pngdec_without_simd(env, node):
    if "PNGdec" not in node.get_path():
        return node
    defines = [d for d in env.get("CPPDEFINES", []) if not _is_s3_define(d)]
    return env.Object(node, CPPDEFINES=defines)


env.AddBuildMiddleware(skip_simd_asm, "*.S")
env.AddBuildMiddleware(pngdec_without_simd, "*.cpp")
