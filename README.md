# VSH&4 VPN — Qt Widgets
Когда то я обещал что сделю на основе VSH vpn, видимо, пришло время
---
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

Пока что только интерфейс
