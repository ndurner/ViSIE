# ViSIE (Video Still Image Extractor)

ViSIE is a work-in-progress tool for extracting high-quality still images from video files with metadata preservation. It features efficient HEIC/HEIF image compression and comprehensive metadata handling, particularly for GoPro and DJI videos.

## Features

- Extract still frames from video files as HEIC/HEIF images
- Superior color fidelity compared to PNG snapshots:
  - Preserves extended-range YUV values directly from the source video
  - Avoids conversions to RGB, preventing rounding and clamping of color data
  - Retains the original color space and related metadata
- Suitable for HDR or advanced post-processing workflows:
  - Preserved extended-range data can serve as a richer starting point for HDR editing software
- Native 8-bit and 10-bit planar YCbCr 4:2:0 export, preserving limited or full range
- HEIC colour signalling for SDR, HLG and PQ, with matching ICC profiles for supported SDR sources
- Requests lossless compression and falls back to lossy quality 100 if the encoder rejects lossless mode
- Preserves video metadata in extracted stills
- Special support for:
  - GoPro cameras (GPS coordinates, speed, altitude, GPSDOP)
    - tested with GoPro Hero 7
  - DJI drones (GPS coordinates, aperture, shutter speed, ISO, exposure bias, digital zoom)
    - tested with DJI Mini 2
  - DJI Osmo Action 6 (tested with 4K 10-bit limited-range BT.709 video)
  - Apple iPhone (tested with iPhone 14 Pro 4K 10-bit HLG video)
- Frame-by-frame navigation with arrow keys
- Interactive timeline slider

## Security Warning

⚠️ Only process video files that you created yourself or trust completely. Processing untrusted media files can pose security risks.

## Requirements

### macOS
- Homebrew package manager
- vcpkg package manager

### Windows
- vcpkg package manager

## Dependencies

- Qt6 (or Qt5)
- libheif 1.20.1
- exiv2
- FFmpeg
- inih

## Build

### Common setup (all platforms)
1. Install dependencies via vcpkg.
2. Export vcpkg environment variables so the build can locate headers/libs:
   - `VCPKG_ROOT` (required)
   - `VCPKG_DEFAULT_TRIPLET` (recommended; e.g. `arm64-osx`, `x64-windows`)

### CMake (preferred)
```bash
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build
```

### qmake (legacy)
```bash
qmake
make
```

## Usage

1. Launch ViSIE
2. Open a video file (File -> Open)
3. Use the timeline slider or arrow keys to navigate to the desired frame
4. Save the current frame (File -> Save or Ctrl+S)
5. Find the saved image in the Pictures folder

## Metadata Support

ViSIE preserves extensive metadata from the source video, with special handling for:

### GoPro Cameras
- Camera serial number, firmware and auto white balance from global GPMF settings
- Exposure time, ISO and color temperature (in EXIF UserComment) sampled within each GPMF packet
- GPS coordinates
- Speed and altitude
- GPS DOP (Dilution of Precision)
- GPS timestamp
- Device name and model

### DJI Osmo Action 6
- Camera make, model, serial number and firmware from the first `djmd` packet
- Exposure time, aperture, ISO and color temperature (in EXIF UserComment) from the packet matching the selected frame's presentation timestamp
- Tested with `dvtm_ac206.proto` recordings. Unrecognized schemas and unmatched frame settings are skipped.

The Osmo reader uses an independent C++ implementation. Thanks to Phil Harvey and the
[ExifTool contributors](https://github.com/exiftool/exiftool/blob/master/lib/Image/ExifTool/DJI.pm)
for documenting DJI protobuf field meanings and providing a way to check extracted values.
[ExifTool is available under the Perl Artistic License or GPL](https://github.com/exiftool/exiftool/blob/master/README).
ViSIE bundles neither ExifTool code nor a DJI schema.

### DJI Drones
- GPS coordinates
- Aperture value
- Shutter speed
- ISO settings
- Exposure bias
- Digital zoom ratio
- Speed data

### Motion metadata

HEIC stills with sensor data include a frame snapshot in the ViSIE XMP namespace
(`https://ndurner.github.io/ViSIE/motion/1.0/`). Inspect it with
`exiftool -G1 -s -XMP:all photo.heic`.

- Osmo Action 6 `AccelerationX/Y/Z` uses DJI axes, converted from g to m/s².
  `AttitudeW/X/Y/Z` preserves the recorded unit quaternion in source order.
  Its reference direction is camera-specific. It does not establish true north.
- GoPro `AccelerationX/Y/Z` (m/s², including gravity) and `AngularVelocityX/Y/Z` (rad/s)
  use the output axes declared by GPMF. Each stream is sampled at the frame's
  fractional position in its packet, assuming evenly spaced readings.
- When recorded, GoPro `Gravity0…2` (GRAV), `CameraOrientation0…3` (CORI, relative
  to capture start) and `ImageOrientation0…3` (IORI, relative to the camera)
  preserve unit vectors and quaternions in GPMF component order.
- `GPSSpeed3D` (m/s) includes vertical motion when GPS5 has a fix. EXIF GPSSpeed
  remains the horizontal speed in km/h.

`AngularSpeed` (rad/s) is the magnitude of the GoPro gyro sample or the Osmo
`EstimatedAngularVelocityX/Y/Z` (rad/s). The Osmo estimate uses the shortest
rotation across two frame intervals around the selected frame (one-sided at
clip boundaries). This accounts for repeated attitudes in 60 fps footage.
Time remapping and stabilization can affect these estimates.

`EstimatedExposureRotationDegrees` multiplies angular speed by exposure time
and converts radians to degrees. It assumes constant rotation. Stabilization,
subject motion and focal length also affect visible blur.

Osmo `PitchDegrees` and `RollDegrees` use the Z-Y-X decomposition of the recorded
attitude. GoPro `EstimatedPitchDegrees` and `EstimatedRollDegrees` assume X right,
Y forward and Z up. They use apparent gravity only within 10% of 1 g. Sustained
acceleration can bias this estimate. Roll is omitted when looking vertically.
Stabilization can change the visible horizon, so ViSIE leaves image pixels and
EXIF orientation independent of camera tilt.

### Shared metadata

Exported stills can include the camera serial number and GPS coordinates. Check these tags before sharing images publicly.

Additional metadata preserved for all sources:
- Color space information
- Creation timestamps
- Device information
- Orientation data

## Current Limitations

- Work in progress, expect bugs and incomplete features
- Dolby Vision 8.4 exports preserve the HLG base image. Dynamic Dolby Vision metadata is omitted.
- The on-screen preview uses 8-bit RGB. HDR colour signalling applies to saved stills.
- Saved files are currently named `visie-000` through `visie-999`
- Some stability issues when handling external storage devices

## License

MIT
