#!/bin/sh
# Build ONScripter for iOS and pack it for a host app as one static library,
# out/ios/dist/libons_embed.a, whose only visible symbols are ons_embed.h's:
# everything inside (ONScripter, SDL2 and add-ons, FreeType, Lua) is made
# local, so it can't meet the host's other copies (another engine's SDL3, FreeType).
#   platforms/embed/build-deps.sh ios   (once)
#   platforms/embed/package.sh
set -e
cd "$(dirname "$0")/../.."
BUILD=out/ios
DIST=$BUILD/dist
DEPS=thirdparty/out/ios/lib
cmake -S platforms/embed -B $BUILD -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=18.0 >/dev/null
cmake --build $BUILD
rm -rf "$DIST"
mkdir -p "$DIST/include"
# Only ons_embed.h's functions (the engine's own ons_embed_ hooks stay inside).
printf '_ons_embed_%s\n' start command frame live error stop free > $BUILD/exports.txt
SDK=$(xcrun --sdk iphoneos --show-sdk-path)
xcrun ld -r -arch arm64 -platform_version ios 18.0 18.0 -syslibroot "$SDK" \
  -exported_symbols_list $BUILD/exports.txt -all_load \
  $BUILD/libons_embed.a $DEPS/libSDL2_mixer.a $DEPS/libSDL2_image.a \
  $DEPS/libSDL2_ttf.a $DEPS/libfreetype.a $DEPS/libSDL2.a \
  -o $BUILD/ons_embed.o
libtool -static -o "$DIST/libons_embed.a" $BUILD/ons_embed.o
cp platforms/embed/ons_embed.h "$DIST/include/"
echo "exported:"; nm -gU "$DIST/libons_embed.a" | grep -v ':$' | grep -v '^$'
echo "ObjC classes:"; nm "$DIST/libons_embed.a" | grep 'OBJC_CLASS_\$' | grep -v ' U ' || true
ls -lh "$DIST"/*.a
