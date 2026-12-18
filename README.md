# VSH&4 VPN — Qt Widgets + Go

VPN-клиент с интерфейсом на Qt 6 (C++) и ядром подключения на Go (встроенный Xray-core).

## Возможности
- Подключение по клиентским JSON-конфигам Xray (VLESS, VMess, Trojan, Shadowsocks; REALITY, XHTTP, WebSocket и др.)
- **Системный VPN (TUN)**: весь трафик компьютера (браузер, приложения, DNS) идёт через туннель
- Локальный SOCKS5/HTTP-прокси из `inbounds` конфига как альтернативный режим
- DNS через туннель (встроенный DNS-прокси, без утечек на роутер)
- Импорт конфигов из файла, вставкой из буфера или перетаскиванием в окно
- Живой счётчик трафика за сеанс
- Тёмная и светлая темы
- Настоящие SVG-флаги стран (249 флагов), автоопределение по `remarks`
- Настройки темы, режима VPN, пути к ядру

## Требования
- Linux (TUN, `iproute2`, `iptables`, `polkit`/`pkexec`)
- Qt 6.4+ (`Widgets`, `Svg`)
- CMake 3.21+
- Компилятор C++17
- Go 1.26+ (для сборки `vshvpn-core`)

Arch Linux:
```bash
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-svg go polkit iptables iproute2
```

Debian/Ubuntu:
```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev libqt6svg6-dev golang-go policykit-1 iptables iproute2
```

## Сборка

Из каталога `qt/main`:

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

CMake автоматически собирает Go-ядро `vshvpn-core` рядом с бинарником.

Запуск:

```bash
./build/vshvpn
```

Установка в систему (бинарник, Go-ядро, `.desktop` и иконка):

```bash
sudo cmake --install build --prefix /usr/local
```

Ядро устанавливается в `/usr/local/libexec/vshvpn/vshvpn-core` и находится приложением автоматически.

## Как работает подключение
- При нажатии кнопки подключения ядро поднимает Xray с локальным SOCKS5/HTTP-прокси.
- В системном режиме (включён по умолчанию) запускается сетевой помощник с правами администратора через `pkexec` — введите пароль пользователя в системном окне polkit.
- Помощник создаёт TUN-интерфейс `vshvpn0`, направляет весь IPv4-трафик (кроме локальной сети и адреса VPN-сервера) в туннель и перенаправляет DNS-запросы в локальный DNS-прокси поверх SOCKS5.
- При отключении или закрытии приложения маршруты, правила и DNS-перенаправление убираются, сеть возвращается в исходное состояние.
- В настройках можно выбрать «Только локальный прокси», если системный режим не нужен — тогда приложение не запрашивает права администратора.

## Структура
- `core/` — Go-ядро (`vshvpn-core`): встроенный Xray-core, TUN-помощник (`nethelper.go`), DNS-прокси (`dnsproxy.go`), управление сессией и статистика трафика
- `qt/main/` — приложение Qt Widgets
- `qt/main/MainScreen/` — главный экран и компоненты
- `qt/main/resources/flags/` — SVG-флаги стран
- `qt/main/MainScreen/Styles/` — тёмная и светлая темы

Конфиги хранятся в `~/.local/share/VSH/VSH VPN/configs.json`, настройки — в `~/.config/VSH/VSH VPN.conf`.
