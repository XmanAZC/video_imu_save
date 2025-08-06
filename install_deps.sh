#!/bin/bash

echo "Installing dependencies for video_stream project..."

sudo apt update

echo "Installing GStreamer development libraries..."
sudo apt install -y \
    libgstreamer1.0-dev \
    libgstreamer-plugins-base1.0-dev \
    libgstreamer-plugins-bad1.0-dev \
    libgstreamer-plugins-good1.0-dev \
    gstreamer1.0-plugins-base \
    gstreamer1.0-plugins-good \
    gstreamer1.0-plugins-bad \
    gstreamer1.0-plugins-ugly \
    gstreamer1.0-libav \
    gstreamer1.0-tools

echo "Installing libiio development libraries..."
sudo apt install -y \
    libiio-dev \
    libiio-utils \
    libiio0

echo "Installing other development tools..."
sudo apt install -y \
    cmake \
    build-essential \
    pkg-config

echo "Dependencies installation completed!"
echo "You can now run ./build.sh to compile the project."
