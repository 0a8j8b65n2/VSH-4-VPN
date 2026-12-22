# VSH VPN — Qt Widgets + Go

## Требования
- Linux: TUN (`/dev/net/tun`), `iproute2`, `iptables`, `polkit` (`pkexec`)
- Qt 6.4 или новее (на Linux: модули Widgets и Svg)
- CMake 3.21+
- C++17
- Go 1.26+ для сборки ядра `vshvpn-core`

Arch Linux:
```bash
sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-svg go polkit iptables iproute2
```

Debian/Ubuntu:
```bash
sudo apt install build-essential cmake ninja-build qt6-base-dev libqt6svg6-dev golang-go policykit-1 iptables iproute2
```

## Сборка

Из папки `qt/main`:

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

CMake собирает Go-ядро из `../../core` и кладёт его рядом с GUI-бинарником (`build/vshvpn-core`).

Запуск:

```bash
./build/vshvpn
```

Установка в систему:

```bash
sudo cmake --install build --prefix /usr/local
```

Будут установлены `bin/vshvpn`, `libexec/vshvpn/vshvpn-core`, `.desktop`-файл и иконка.

## Как пользоваться
- Нажмите на карточку сервера или «Изменить», чтобы открыть список конфигураций.
- Добавьте JSON-конфиг Xray или ключ `vless://` файлом (`.json`/`.txt`), кнопкой «Вставить JSON / vless» или перетащите файл/ссылку в окно. Несколько ключей `vless://` можно вставить или загрузить за один раз.
- Имя и флаг страны определяются из `remarks`; примеры: `🇩🇪 Germany-1` → флаг Германии.
- Если целевой сервер недоступен напрямую, включите мост в окне редактирования конфигурации или оставьте «Автоматически»: ядро на Go направит подключение через другой рабочий конфиг.
- Выберите конфиг и нажмите «Выбрать», затем большую кнопку подключения.
- По умолчанию включён системный VPN: весь трафик идёт через туннель, при подключении появится системный запрос пароля (`pkexec`/polkit).
- После подключения под статусом показывается режим (`Системный VPN · TUN vshvpn0`) и адрес локального прокси.
- Кнопка «⋯» открывает настройки: тема, режим VPN (системный TUN или только локальный прокси), путь к ядру `vshvpn-core`.

Конфиги хранятся в `~/.local/share/VSH/VSH VPN/configs.json`, настройки — в `~/.config/VSH/VSH VPN.conf`.

## Структура
- `../../core/` — Go-ядро: встроенный Xray-core, разбор `vless://`, локальный мост, TUN-помощник, DNS-прокси, подключение, порты, статистика трафика
- `main.cpp` — запуск приложения
- `VlessLink.*` — разбор и нормализация ссылок `vless://` для интерфейса
- `Theme.*` — применение тёмной/светлой темы
- `CoreClient.*` — JSON-протокол с Go-ядром через stdin/stdout
- `ConfigStore.*` — хранение и разбор конфигураций
- `CountryData.*` — страны, определение по remarks, SVG-флаги
- `ConfigDialog.*`, `ConfigEditDialog.*` — управление конфигурациями
- `SettingsDialog.*` — настройки
- `MainScreen/` — главный экран
- `MainScreen/Components/` — компоненты интерфейса
- `MainScreen/Styles/` — `dark.qss` и `light.qss`
- `resources/flags/` — SVG-флаги стран
