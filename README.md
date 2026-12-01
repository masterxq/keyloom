# Moblix Keyboard

An on-screen keyboard for Plasma Mobile, derived from
[plasma-keyboard](https://invent.kde.org/plasma/plasma-keyboard) 6.8.3 (Qt Virtual Keyboard, Wayland
input-method-unstable-v1). It installs next to plasma-keyboard under its own names and is selected like any other
virtual keyboard in System Settings ("Virtual Keyboard") or with

    kwriteconfig6 --notify --file kwinrc --group Wayland --key InputMethod /usr/share/applications/org.codeberg.moblix.keyboard.desktop

## What it adds to plasma-keyboard

- A strip above the keys with word suggestions and actions (paste, copy and cut of the selected text, speech input).
- Word prediction from an n-gram language model: the suggestions take the preceding words into account, are ranked
  by probability and include corrections of mistyped words, not only completions of the typed prefix. The keyboard
  learns from what is typed; the learned data stays in the user's home directory. Nothing is learned or suggested in
  password fields and fields marked as sensitive.
- Speech input that runs completely on the device (NeMo FastConformer transducer models through ONNX Runtime).
- Lower key rows, so that the keyboard with the suggestion strip covers about as much of the screen as
  plasma-keyboard without it.

## Building

    cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
    ninja -C build

Dependencies are those of plasma-keyboard plus ONNX Runtime (`libonnxruntime-dev`) and Qt Multimedia.

## License

GPL as plasma-keyboard; see the SPDX headers and `LICENSES/`. Language and speech models are separate data files
with their own licenses (see `data/README.md`).

Parts of the code added on top of plasma-keyboard were written with the help of an AI assistant.
