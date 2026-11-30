# PlatformIO pre-script for the Metalio Plus env: the S31 toolchain's GCC defaults to C23, where `bool`,
# `true` and `false` are keywords, so C libraries that typedef their own bool (ricmoo/QRCode) stop compiling.
# Build C sources as GNU C17, as the IDF 5 toolchains of the other envs do.
Import("env")  # noqa: F821

env.Append(CFLAGS=["-std=gnu17"])  # noqa: F821
