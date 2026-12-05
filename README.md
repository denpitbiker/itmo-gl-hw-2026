# HW02 Morphing

The Morph slider opens the Colosseum into a straight arcade. Use the display menu to compare the scene with and without SSAO or view the raw and filtered buffers.

## Run

Open `CMakeLists.txt` in Qt Creator with a desktop Qt 6 kit, or run these commands on macOS with Homebrew Qt.

```sh
cmake -S . -B build-morph -DCMAKE_PREFIX_PATH="$(brew --prefix qtbase)" -DCMAKE_BUILD_TYPE=Release
cmake --build build-morph --parallel
./build-morph/itmo-gl-hw-2026
```

## Camera

Hold the left mouse button and drag to look around. WASD moves the camera, Q/E moves it down/up, Shift speeds it up, and R resets the view.

[Coliseum from Poly by Google](https://sketchfab.com/3d-models/coliseum-from-poly-by-google-53f641690ca14a1382d9318309d5be1d) by IronEqual is licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
