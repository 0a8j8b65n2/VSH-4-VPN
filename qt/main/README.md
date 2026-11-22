# VSH VPN — Qt Widgets

## Требования
- Qt 6.4 или новее
- CMake 3.21+
- C++17
- Компилятор C++ (MSVC, MinGW или GCC)

## Сборка

Из папки `qt/main`:

```bash
cmake -S . -B build
cmake --build build
```

Запуск:

```bash
./build/VSHVPN
```

На Windows исполняемый файл будет находиться в каталоге сборки (например, `build/Debug/VSHVPN.exe`).

## Структура
- `main.cpp` — запуск приложения
- `MainScreen/` — главный экран
- `MainScreen/Components/` — переиспользуемые UI-компоненты
- `MainScreen/Styles/` — стили интерфейса

Сейчас переключатель подключения демонстрационный: он меняет состояние интерфейса, но не создаёт VPN-туннель.
