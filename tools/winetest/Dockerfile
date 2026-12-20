# Wine to run an original 32-bit game, and the compiler for the hooks that give it the clock and keys of a scripted run.
FROM debian:bookworm-slim
RUN dpkg --add-architecture i386 && apt-get update && apt-get install -y --no-install-recommends wine wine32:i386 xvfb xauth gcc-mingw-w64-i686 && rm -rf /var/lib/apt/lists/*
