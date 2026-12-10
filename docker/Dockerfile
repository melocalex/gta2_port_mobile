# Build environment: Debian 12 (bookworm) cross toolchain for MIPS32r2 little-endian + a static SDL 1.2 for mipsel.
# Toolchain used for the first release: gcc/g++ mipsel-linux-gnu 12.2.0-14 (Debian), binutils 2.40, glibc 2.36 (static).
# NOTE: the handheld firmware's own toolchain is GCC 6.3 (Codescape 2018.09); this image is NOT that toolchain.
FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
      gcc-mipsel-linux-gnu g++-mipsel-linux-gnu binutils-mipsel-linux-gnu make ccache python3 git ca-certificates file \
      qemu-user-static \
 && rm -rf /var/lib/apt/lists/*

# SDL 1.2 (LGPL-2.1), static, only the video drivers a handheld can use (dummy, fbcon). Pinned commit of libsdl-org/SDL-1.2.
ARG SDL_COMMIT=5e4a697ce85f31fd59579ccac7b7c416d454760e
RUN git init -q /tmp/sdl && cd /tmp/sdl \
 && git remote add origin https://github.com/libsdl-org/SDL-1.2.git \
 && git fetch -q --depth 1 origin "$SDL_COMMIT" && git checkout -q FETCH_HEAD \
 && ./configure --host=mipsel-linux-gnu --prefix=/opt/sdl-mipsel --disable-shared --enable-static \
      --disable-video-x11 --disable-x11-shared --disable-video-directfb --disable-video-svga --disable-video-aalib \
      --disable-video-caca --disable-video-opengl --disable-alsa --disable-oss --disable-esd --disable-pulseaudio \
      --disable-arts --disable-nas --disable-diskaudio --disable-mintaudio --disable-cdrom --disable-input-tslib \
      CFLAGS="-O2 -mips32r2 -mhard-float" \
 && make -j"$(nproc)" && make install && rm -rf /tmp/sdl
ENV PATH="/opt/sdl-mipsel/bin:${PATH}"
