# PlatformIO extra script: the project's strict warnings, as errors, for OUR shared code only (sdv_common_components/), not for the vendor's headers
# and sources, which do not pass them (WString.h, FreeRTOS macros). The frame code is also checked with the full set on the laptop, natively and with q++.
Import("env")

STRICT = ["-Wall", "-Wextra", "-Wpedantic", "-Wconversion", "-Wsign-conversion", "-Wshadow", "-Wold-style-cast", "-Werror"]


def strict(env, node):
    return env.Object(node, CCFLAGS=env["CCFLAGS"] + STRICT)


env.AddBuildMiddleware(strict, "*/sdv_common_components/*")
