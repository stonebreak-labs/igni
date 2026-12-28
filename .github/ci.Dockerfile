FROM ubuntu:26.04

LABEL org.opencontainers.image.source="https://github.com/stonebreak-labs/igni"
LABEL org.opencontainers.image.description="Minimal multi-arch C11, musl, freestanding wasm32 & Wayland/Vulkan SDK CI toolchain for Igni"
LABEL org.opencontainers.image.licenses="MIT"

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates git make gawk binutils brotli gzip tar \
        gcc libc6-dev clang libclang-rt-21-dev lld musl-tools binaryen pkg-config \
        libwayland-dev libwayland-bin wayland-protocols \
        libvulkan-dev glslc spirv-tools libxkbcommon-dev \
        libfreetype-dev libharfbuzz-dev libfontconfig-dev libpng-dev \
    && rm -rf /var/lib/apt/lists/* \
    && git config --system --add safe.directory '*'
