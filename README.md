# lottie
This filter draws Lottie animations with ThorVG, in the three forms of the
format: JSON (`.json`), dotLottie (`.lottie`, the first animation of the
archive's manifest) and Telegram stickers (`.tgs`).

The pictures are raw RGB on white, at the rate of the animation, drawn as the
filters that follow ask for them: straight to a `<canvas>`, or, with `rgbyuv`,
`libx264` and `mp4mx`, to a `<video>`. An animation smaller than 512 pixels is
enlarged so that its longer side has 512, and one larger than 1920 is reduced.

What differs from the reference player (lottie-web):
- expressions, the scripts that some animations contain, are not run: what they
  move stays where the file puts it;
- texts are drawn only when the file has the outlines of its letters;
- pictures are read from the file itself, never from another address, in PNG or
  JPEG.

ThorVG comes with a patch (`thorvg.patch`, among the sources of the player's
third-party libraries) that reads what files older than Lottie 4.4.18 write
otherwise: colours from 0 to 255, and closed paths.

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute lottie_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
