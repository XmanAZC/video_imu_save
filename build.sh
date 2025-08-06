#!/bin/bash

echo "Building video_stream project..."

mkdir -p build
cd build

cmake ..

make -j$(nproc)

if [ $? -eq 0 ]; then
    echo "Build successful!"
    echo "Executable created: ./video_stream"
    echo ""
    echo "Usage examples:"
    echo "  ./video_stream -o my_video"
    echo "  ./video_stream -o test_recording -b 8000000 -i 10"
    echo "  ./video_stream -h  # for help"
else
    echo "Build failed!"
    exit 1
fi
