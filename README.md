<div align="center">

# Telemetry Metrics Collector

**Утилита для приёма телеметрии и расчёта метрик качества связи (Windows)**

Приём потока измерений от сетевых устройств, подсчёт потерь пакетов
и статистики с экспортом результатов в CSV.

[Лицензия MIT] [C++17] [Windows]

</div>

---

## О проекте

`tmc` — программная часть ВКР по сравнительному анализу IoT-протоколов
(Wi-Fi, BLE, LoRa, Zigbee) на измерительном стенде ESP32. Проект спроектирован
универсально: ядро расчёта метрик не привязано к транспорту, источники данных
подключаются адаптерами (UDP сейчас, file replay — в планах).

**Ключевые возможности:**

- приём телеметрии по UDP с любого числа узлов;
- подсчёт потерь по sequence number — устойчив к дубликатам и перезапуску отправителя;
- онлайн-статистика по алгоритму Уэлфорда (среднее, стандартное отклонение);
- воспроизведение логов из файла — тестирование всей цепочки без реального железа (в планах);
- экспорт результатов в CSV (в планах);
- конфигурирование через аргументы командной строки.

## Сборка (Windows)

Требования: CMake ≥ 3.16, Visual Studio 2022 (Desktop development with C++)
или MSVC Build Tools. Также собирается под MinGW-w64.

```bat
git clone https://github.com/AtaRteN-XD/telemetry-metrics-collector.git
cd telemetry-metrics-collector
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

*Путь к exe зависит от генератора: build\Release\tmc.exe для генератора Visual Studio, out\build\x64-Debug\tmc.exe при сборке из Visual Studio с пресетами CMake (Ninja).*

## Быстрый старт

**1. Запуск приёмника:**

```bat
build\Release\tmc.exe --port 5005
```
> флаги --output и --duration зарезервированы, заработают в v0.2

**2. Тестовый поток** (второй терминал, без реального железа):

```bat
python tools\tmc_sender.py --port 5005 --count 200 --interval-ms 50 --drop-every 10 --dup-every 25
```

Cводка: recv 184, lost 19, dups 4, loss% ≈ 9.4

**3. Остановка:** Ctrl+C — сводка по узлам печатается на экран.

## Формат пакета телеметрии

Пакет — фиксированная бинарная структура (little-endian):

| Смещение | Размер | Поле | Тип | Описание |
|----------|--------|------|-----|----------|
| 0 | 4 | magic | uint32 | метка протокола `0x544D4331` («TMC1») |
| 4 | 2 | node_id | uint16 | идентификатор узла |
| 6 | 4 | seq | uint32 | номер пакета (для подсчёта потерь) |
| 10 | 8 | timestamp_us | uint64 | микросекунды с эпохи на стороне отправителя |
| 18 | 4 | payload_len | uint32 | размер полезной нагрузки |
| 22 | N | payload | bytes | полезная нагрузка (эхо-данные для замера RTT) |

Парсинг — побайтовый little-endian, без `reinterpret_cast` структур: корректно
на любой платформе независимо от выравнивания и endianness хоста.

## Архитектура

```mermaid
flowchart LR
    A["Источник<br>ESP32 / лог-файл"] --> B["Адаптер<br>udp / file / mqtt, ..."]
    B --> C["Ядро (core)<br>парсинг → метрики"]
    C --> D["Вывод<br>CSV / консоль"]
```

Принцип: **ядро не знает про транспорт**. Ядро работает с типом `Packet`;
адаптеры — конвертеры «транспорт → Packet». Новый источник данных = новый
адаптер, ядро не меняется.

## Структура репозитория

```
telemetry-metrics-collector/
├── README.md
├── CMakeLists.txt
├── docs/
│   ├── architecture.md        # схема и принципы слоёв
│   ├── protocol.md            # формат пакета телеметрии
│   └── metrics.md             # методика расчёта метрик
├── include/tmc/               # публичные заголовки ядра
├── src/
│   ├── core/                  # парсинг, статистика
│   ├── adapters/              # udp_receiver (file_replay — в планах)
│   ├── pipeline.h / .cpp      # учёт потерь по seq
│   ├── cli.h / .cpp           # разбор аргументов
│   └── main.cpp               # цикл приёма, WSAPoll, Ctrl+C
├── tests/                     # smoke-тесты ядра (CTest)
├── firmware/                  # прошивка ESP32-отправителя (в планах)
└── tools/                     # tmc_sender.py — тестовый отправитель
```

## Разработка

```bat
cmake -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build --config Debug
cd build && ctest -C Debug
```

## Roadmap

- [x] **v0.1** — скелет, приём UDP, парсинг пакета, сводка в консоль
- [ ] **v0.2** — расчёт задержек (echo-RTT), экспорт CSV, file_replay
- [ ] **v0.3** — перцентили p50/p95/p99, конфиг-файл, графики
- [ ] **v1.0** — стабильная версия, использованная в реальном исследовании (ВКР)

## Лицензия

Проект распространяется под лицензией MIT — см. [LICENSE](LICENSE).
