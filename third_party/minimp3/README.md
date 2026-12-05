# minimp3 MP3 decoder

[minimp3](https://github.com/lieff/minimp3) by lieff, commit `48e3a085f0e1a99446b34614e1e7f17f09dc2e82`, as
EchoPoint (hva-org/echopoint, MIT) vendors it in `lib/minimp3`. Only `minimp3.h` and `LICENSE` come from upstream;
`minimp3_ex.h`, the player, tests and fuzzers are left out.

`minimp3.h` is unmodified. `minimp3.c` (EchoPoint's, not upstream) compiles the header-only decoder once with
`MINIMP3_ONLY_MP3` (Layer III only) and `MINIMP3_NO_SIMD` (portable C).

License: CC0-1.0 (public domain dedication), see `LICENSE`.

Only the Metalio Plus firmware builds it (the audiobook player, `CROSSINK_AUDIOBOOK`, src/audio/AudiobookEngine.cpp):
it is listed in that env's `lib_deps`. Do not reformat these files.
