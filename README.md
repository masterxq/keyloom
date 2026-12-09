# Keyloom

An on-screen keyboard for Plasma Mobile and other Plasma sessions with KWin (Wayland input-method-unstable-v1). It
started as a fork of [plasma-keyboard](https://invent.kde.org/plasma/plasma-keyboard) and has its own keys, text
handling and panel since 1.0; it no longer uses Qt Virtual Keyboard. It installs under its own names and is selected
like any other virtual keyboard in System Settings ("Virtual Keyboard") or with

    kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod /usr/share/applications/io.github.masterxq.keyloom.desktop

## Features

- Keys drawn and hit-tested in one item: a tap counts for the nearest key, a second finger commits the first key
  (fast two-thumb typing), long press offers alternatives (digits on the top row, accented letters), backspace
  repeats, a swipe on the space bar moves the cursor. Layouts German (QWERTZ) and English (QWERTY), symbol pages,
  number and phone pads; e-mail and URL fields get "@" or "/" next to the space bar.
- A copy of the field's text that follows what the application reports and copes with applications that report
  late, twice or not at all; word suggestions, corrections and automatic capitals work on this copy.
- A strip above the keys with word suggestions, the clipboard chip (the text copied last, for two minutes after it
  changed; without text in password fields and for password managers), copy and cut of the selected text and speech
  input. A menu button opens the "more" level: edit page (cursor keys, select all, undo, redo where the field allows
  it), clipboard history (Klipper), settings, language and hiding the keyboard. On a locked screen only the language
  can be changed.
- Word prediction from an n-gram language model: the suggestions take the preceding words into account and include
  corrections of mistyped words. Optional automatic correction of clear typing errors, undone by backspace. The
  keyboard learns from what is typed; the learned data stays in the user's home directory. Nothing is learned or
  suggested in password fields and fields marked as sensitive.
- Speech input that runs completely on the device (NeMo transducer models through ONNX Runtime). German dictation
  writes numbers as digits where written German uses them ("am 15. August 1940", "14:30 Uhr", "3,5 Prozent").
- Suggestions and dictation follow the selected language; the language tile switches through the enabled languages.
  When the language lacks a model, the tile names what is missing.

Languages with models: German, English. Requests for further languages are welcome as
[issues](https://github.com/masterxq/keyloom/issues).

## Building

    cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
    ninja -C build

Dependencies: Qt 6 (Quick, Wayland client, Multimedia, D-Bus), KF6 (Config, CoreAddons, Crash, GuiAddons, I18n,
KCMUtils, Kirigami), Wayland, xkbcommon and ONNX Runtime (`libonnxruntime-dev`); `debian/control` lists the packages.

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

GPL; see the SPDX headers and `LICENSES/`. Language and speech models are separate data files
with their own licenses, named in the SOURCES files `tools/data/build-data.sh` writes next to them: the word models are
built from the Common Voice sentence collection (CC0-1.0) and Tatoeba (CC-BY-2.0-FR), the speech models are NVIDIA
NeMo models (CC-BY-4.0).

Parts of the code were written with the help of an AI assistant.
