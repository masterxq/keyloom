# Keyloom

An on-screen keyboard for Plasma, derived from [plasma-keyboard](https://invent.kde.org/plasma/plasma-keyboard) 6.8.3
(Qt Virtual Keyboard, Wayland input-method-unstable-v1). It runs in any Plasma session with KWin, installs next to
plasma-keyboard under its own names and is selected like any other virtual keyboard in System Settings ("Virtual
Keyboard") or with

    kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod /usr/share/applications/io.github.masterxq.keyloom.desktop

## What it adds to plasma-keyboard

- A strip above the keys with word suggestions and actions (paste, copy and cut of the selected text, speech input).
- Word prediction from an n-gram language model: the suggestions take the preceding words into account, are ranked
  by probability and include corrections of mistyped words, not only completions of the typed prefix. The keyboard
  learns from what is typed; the learned data stays in the user's home directory. Nothing is learned or suggested in
  password fields and fields marked as sensitive.
- Speech input that runs completely on the device (NeMo transducer models through ONNX Runtime). German dictation
  writes numbers as digits where written German uses them ("am 15. August 1940", "14:30 Uhr", "3,5 Prozent").
- Suggestions and dictation follow the language of the active layout. Each language has its models in separate
  packages; when the active language lacks one, an info button in the strip names what is missing.
- Lower key rows, so that the keyboard with the suggestion strip covers about as much of the screen as
  plasma-keyboard without it.

Languages with models: German, English. Requests for further languages are welcome as
[issues](https://github.com/masterxq/keyloom/issues).

## Building

    cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
    ninja -C build

Dependencies are those of plasma-keyboard plus ONNX Runtime (`libonnxruntime-dev`), Qt Multimedia and KF6 GuiAddons.

The models are not part of the source tree. `tools/data/build-data.sh <out> <download dir>` downloads their inputs
(pinned by SHA-256) and builds `<out>/prediction/<lang>.lm` and `<out>/speech/<lang>/` for German and English; the
keyboard looks for them under `keyloom/prediction` and `keyloom/speech/<lang>` in the data directories (e.g.
`/usr/share`).

## Debian packages

`debian/build.sh` builds the Debian packages of the committed tree in a container: source package `keyloom`
(`debian/`, the keyboard) and, with `--data`, source package `keyloom-data` (`tools/data/debian/`, the model packages
`keyloom-prediction-de`, `keyloom-prediction-en`, `keyloom-speech-de`, `keyloom-speech-en`). GitHub Actions build the
arm64 packages from main and publish them to the APT registry
[codeberg.org/tuxling](https://codeberg.org/tuxling/-/packages) (suite `testing`): `keyloom` on every push, the
model packages only when their inputs (`tools/data`, `tools/lm`) change.

## License

GPL as plasma-keyboard; see the SPDX headers and `LICENSES/`. Language and speech models are separate data files
with their own licenses, named in the SOURCES files `tools/data/build-data.sh` writes next to them: the word models are
built from the Common Voice sentence collection (CC0-1.0) and Tatoeba (CC-BY-2.0-FR), the speech models are NVIDIA
NeMo models (CC-BY-4.0).

Parts of the code added on top of plasma-keyboard were written with the help of an AI assistant.
