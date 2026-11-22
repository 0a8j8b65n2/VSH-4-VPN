# VSH&4 VPN — Qt Widgets
I promised to build something based on VSH VPN, and it seems the time has come.
---
## Requirements
- Qt 6.4 or newer
- CMake 3.21+
- C++17
- C++ compiler (MSVC, MinGW, or GCC)

## Building

From the `qt/main` directory:

```bash
cmake -S . -B build
cmake --build build
```

Running:

```bash
./build/VSHVPN
```

On Windows, the executable will be located in the build directory (e.g., `build/Debug/VSHVPN.exe`).

## Structure
- `main.cpp` — application entry point
- `MainScreen/` — main screen
- `MainScreen/Components/` — reusable UI components
- `MainScreen/Styles/` — interface styles

For now, this is just the interface.
