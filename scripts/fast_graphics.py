# The project is built for size (-Os) to fit the 1.9 MB OTA partition. Build
# only the graphics hot path for speed (-O2).
Import("env")

HOT = ("Arduino_Canvas.cpp", "Arduino_ESP32QSPI.cpp", "Arduino_NV3041A.cpp",
       "Arduino_TFT.cpp", "Arduino_GFX.cpp", "display.cpp")


def optimize(env, node):
    # Already compiled by another middleware (PNGdec): nothing to do
    if not hasattr(node, "get_path"):
        return node
    if node.get_path().replace("\\", "/").split("/")[-1] not in HOT:
        return node
    flags = [f for f in env.get("CCFLAGS", []) if f != "-Os"] + ["-O2"]
    return env.Object(node, CCFLAGS=flags)


env.AddBuildMiddleware(optimize, "*.cpp")
