/*
 * The image's glibc is 2.36. Newer toolchains bind a few functions to
 * versions added since (build-arm.sh checks for any); these keep them on
 * the versions the image has. The behaviour is the same for finite input.
 */
#pragma once
__asm__(".symver fmod,fmod@GLIBC_2.4");
