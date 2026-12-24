#!/bin/sh
# Build SDL2 and its add-ons (static) for the embedded ONScripter:
#   platforms/embed/build-deps.sh ios|macos
# Sources in thirdparty/src (SDL2, SDL2_mixer, SDL2_ttf, SDL2_image release
# tarballs, unpacked); output in thirdparty/out/<platform>.
# SDL2 is built without video (the host shows the frames) or input devices:
# events, timers, audio and surfaces only. Its ObjC class is renamed so it
# can't meet another SDL's in the same app.
set -e
cd "$(dirname "$0")/../.."
PLATFORM=${1:?ios or macos}
SRC=$PWD/thirdparty/src
OUT=$PWD/thirdparty/out/$PLATFORM
BUILD=$PWD/thirdparty/build/$PLATFORM
case $PLATFORM in
  ios) SYS="-DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0" ;;
  macos) SYS="-DCMAKE_OSX_DEPLOYMENT_TARGET=13.0" ;;
  *) echo "ios or macos"; exit 1 ;;
esac
COMMON="-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 $SYS
  -DCMAKE_INSTALL_PREFIX=$OUT -DCMAKE_PREFIX_PATH=$OUT -DCMAKE_FIND_ROOT_PATH=$OUT -DSDL2_DIR=$OUT/lib/cmake/SDL2 -DBUILD_SHARED_LIBS=OFF
  -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -Wno-dev
"
CFLAGS="-fno-common -DSDLInterruptionListener=SDL2EmbedInterruptionListener"
build() {
  name=$1; shift
  cmake -S "$SRC/$name" -B "$BUILD/$name" $COMMON "-DCMAKE_C_FLAGS=$CFLAGS" "$@" >/dev/null
  cmake --build "$BUILD/$name" >/dev/null
  cmake --install "$BUILD/$name" >/dev/null
  echo "built $name"
}
build SDL2-2.30.10 -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF \
  -DSDL_VIDEO=OFF -DSDL_RENDER=OFF -DSDL_JOYSTICK=OFF -DSDL_HAPTIC=OFF \
  -DSDL_HIDAPI=OFF -DSDL_SENSOR=OFF -DSDL_POWER=OFF -DSDL_FILESYSTEM=ON \
  -DSDL_LOCALE=OFF -DSDL_MISC=OFF -DSDL2_DISABLE_SDL2MAIN=ON
build SDL2_ttf-2.22.0 -DSDL2TTF_VENDORED=ON -DSDL2TTF_HARFBUZZ=OFF \
  -DSDL2TTF_SAMPLES=OFF -DSDL2TTF_INSTALL=ON
build SDL2_mixer-2.8.0 -DSDL2MIXER_VENDORED=OFF -DSDL2MIXER_SAMPLES=OFF \
  -DSDL2MIXER_OPUS=OFF -DSDL2MIXER_FLAC=ON -DSDL2MIXER_FLAC_LIBFLAC=OFF \
  -DSDL2MIXER_FLAC_DRFLAC=ON -DSDL2MIXER_MOD=OFF -DSDL2MIXER_MIDI_FLUIDSYNTH=OFF \
  -DSDL2MIXER_MIDI_TIMIDITY=ON -DSDL2MIXER_MIDI_NATIVE=OFF -DSDL2MIXER_WAVPACK=OFF -DSDL2MIXER_GME=OFF \
  -DSDL2MIXER_MP3=ON -DSDL2MIXER_MP3_MINIMP3=ON -DSDL2MIXER_MP3_MPG123=OFF \
  -DSDL2MIXER_VORBIS=STB
build SDL2_image-2.8.4 -DSDL2IMAGE_VENDORED=OFF -DSDL2IMAGE_SAMPLES=OFF \
  -DSDL2IMAGE_BACKEND_STB=ON -DSDL2IMAGE_BACKEND_IMAGEIO=OFF \
  -DSDL2IMAGE_AVIF=OFF -DSDL2IMAGE_JXL=OFF -DSDL2IMAGE_TIF=OFF \
  -DSDL2IMAGE_WEBP=OFF -DSDL2IMAGE_QOI=ON
ls "$OUT/lib"
