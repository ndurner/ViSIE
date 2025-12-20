# config.pri (machine-specific overrides, but portable by default)
#
# Prefer environment-driven discovery so this file can be committed to GitHub.
# Set these as needed in your shell or CI:
#   VCPKG_ROOT=/path/to/vcpkg
#   VCPKG_DEFAULT_TRIPLET=arm64-osx (or x64-windows, x64-linux, ...)

VCPKG_ROOT = $$getenv(VCPKG_ROOT)
isEmpty(VCPKG_ROOT) {
    message("VCPKG_ROOT not set; using system include/lib paths only.")
} else {
    VCPKG_TRIPLET = $$getenv(VCPKG_DEFAULT_TRIPLET)
    isEmpty(VCPKG_TRIPLET) {
        VCPKG_TRIPLET = $$getenv(VCPKG_TARGET_TRIPLET)
    }
    isEmpty(VCPKG_TRIPLET) {
        macx: VCPKG_TRIPLET = arm64-osx
        win32: VCPKG_TRIPLET = x64-windows
        unix:!macx: VCPKG_TRIPLET = x64-linux
    }

    VCPKG_INSTALLED = $$VCPKG_ROOT/installed/$$VCPKG_TRIPLET
    INCLUDEPATH += $$VCPKG_INSTALLED/include
    LIBS += -L$$VCPKG_INSTALLED/lib

    # FFmpeg (vcpkg)
    LIBS += -lavformat -lavcodec -lavutil -lswscale -lswresample

    # inih (required by exiv2 static builds)
    win32: LIBS += inih
    unix:  LIBS += -linih
}
