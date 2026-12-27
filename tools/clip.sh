#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build assets
export PATH="$PWD/../toolchain/jdk8/Contents/Home/bin:$PATH"
javac -d build tools/TimingClip.java
java -Djava.awt.headless=true -cp build TimingClip build/beat.pcm >build/clip.raw
../toolchain/media/imageio_ffmpeg/binaries/ffmpeg-macos-* -v error -y \
    -f rawvideo -pix_fmt bgr24 -s 640x360 -r 25 -i build/clip.raw \
    -f s16le -ar 44100 -ac 1 -i build/beat.pcm \
    -c:v libx264 -profile:v baseline -level:v 3.0 -pix_fmt yuv420p -g 25 -bf 0 \
    -crf 19 -c:a aac -b:a 64k -movflags +faststart assets/beat.mp4
