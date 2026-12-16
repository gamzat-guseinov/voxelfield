#!/usr/bin/env bash
# Сборка APK Voxelfield. Запускается в GitHub Actions из корня репозитория.
# SDL2 скачивается во время сборки. Старые функции OpenGL выполняет gles_compat.c (внутри проекта).
set -euo pipefail
if [ -z "${ANDROID_HOME:-}" ]; then
  echo "Этот скрипт работает только внутри GitHub Actions. Запускайте из корня проекта:  bash build.sh"
  exit 1
fi
ROOT="$(pwd)"
W="$ROOT/_apkbuild"; rm -rf "$W"; mkdir -p "$W"; cd "$W"

echo "== SDL2"
SDL_OK=0
for tag in release-2.30.11 release-2.30.10 release-2.30.9 release-2.30.8 release-2.30.7 release-2.30.0 release-2.28.5; do
  if git clone --depth 1 --branch "$tag" https://github.com/libsdl-org/SDL.git SDL 2>/dev/null; then echo "SDL $tag"; SDL_OK=1; break; fi
done
[ $SDL_OK = 1 ] || { echo "не удалось скачать SDL2"; exit 1; }

echo "== проект Android"
cp -r SDL/android-project app
rm -rf app/app/jni/SDL; mkdir -p app/app/jni
ln -s "$W/SDL" app/app/jni/SDL
mkdir -p app/app/jni/src
cp "$ROOT"/*.c "$ROOT"/*.h "$ROOT"/*.inc app/app/jni/src/
cp "$ROOT/android/Android.mk" app/app/jni/src/Android.mk
ln -s "$W/SDL/include" app/app/jni/src/SDL2      # игра подключает <SDL2/SDL.h>
echo 'APP_ABI := arm64-v8a
APP_PLATFORM := android-24' > app/app/jni/Application.mk
for d in mdpi hdpi xhdpi xxhdpi xxxhdpi; do
  mkdir -p app/app/src/main/res/mipmap-$d
  cp "$ROOT/android/res/mipmap-$d/ic_launcher.png" app/app/src/main/res/mipmap-$d/
done
cp "$ROOT/android/res/strings.xml" app/app/src/main/res/values/strings.xml

python3 - <<'PY'
import re
g=open('app/app/build.gradle').read()
g=re.sub(r'applicationId\s*=?\s*"[^"]*"','applicationId "com.voxelfield.game"',g)
g=re.sub(r'abiFilters\s*[^\n]*','abiFilters "arm64-v8a"',g)
g=re.sub(r'APP_PLATFORM=android-\d+','APP_PLATFORM=android-24',g)
open('app/app/build.gradle','w').write(g)
m=open('app/app/src/main/AndroidManifest.xml').read()
perm='''<uses-permission android:name="android.permission.INTERNET" />
    <uses-permission android:name="android.permission.ACCESS_NETWORK_STATE" />
    <uses-permission android:name="android.permission.ACCESS_WIFI_STATE" />
    <uses-permission android:name="android.permission.CHANGE_WIFI_MULTICAST_STATE" />
    '''
if 'permission.INTERNET' not in m:
    m=m.replace('<application',perm+'<application',1)
m=re.sub(r'android:screenOrientation="[^"]*"','android:screenOrientation="sensorLandscape"',m)
if 'screenOrientation' not in m:
    m=m.replace('<activity','<activity android:screenOrientation="sensorLandscape"',1)
open('app/app/src/main/AndroidManifest.xml','w').write(m)
PY

echo "== gradle"
cd app
if [ -x ./gradlew ]; then ./gradlew --no-daemon assembleDebug; else gradle --no-daemon assembleDebug; fi
APK="$(find . -name '*.apk' -path '*debug*' | head -1)"
[ -n "$APK" ] || { echo "APK не найден"; exit 1; }
mkdir -p "$ROOT/out"; cp "$APK" "$ROOT/out/voxelfield.apk"
echo "готово: out/voxelfield.apk"
