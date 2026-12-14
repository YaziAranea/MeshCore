# Сборка прошивки из исходников

## Требования

- Git.
- Python 3, доступный PlatformIO.
- PlatformIO Core `6.1.19` (проверенная версия) или расширение PlatformIO IDE для Visual Studio Code.
- Интернет при первой сборке для загрузки toolchain и библиотек.
- Несколько гигабайт свободного места под `.pio` и пакеты PlatformIO.

Репозиторий фиксирует `nordicnrf52@10.11.0`, nRF52 framework fork и ключевые Git-ссылки через `platformio.ini`. Часть библиотек из PlatformIO Registry задана совместимыми диапазонами версий, поэтому побитовое совпадение сборок на разных датах не обещается. Не заменяйте зависимости вручную перед первой успешной сборкой. Для CLI проверенную версию можно установить командой `python -m pip install platformio==6.1.19`.

Официальная база SmartUI 0.25 — MeshCore Companion 1.19.0, commit `a2921870ce519bc05db29e1a8aa6d717ba19624c`. Сохранённые дополнения PowerSaving происходят из `a27e78e4da1389055b6dd16ce473112d25c8a5cd`. В Git сохранено слияние обеих историй. [Решения переноса](MIGRATION_1.19_RU.md). Для воспроизведения используйте commit опубликованного `RELEASE-MANIFEST.json`, а не вершину изменяемой ветки. nRF52 GCC 14.2 закреплён пакетом `1.140201.0`; штатная flash-разметка ExtraFS сохранена.

## Получение исходников

```powershell
git clone https://github.com/YaziAranea/MeshCore.git
Set-Location MeshCore
git switch --detach refs/tags/smartui-0.25
```

Исходники опубликованного SmartUI 0.25 для семи плат закреплены тегом `smartui-0.25`; предыдущий стабильный выпуск — `smartui-0.23`, предрелиз — `smartui-0.24`. Точная ревизия указана в `RELEASE-MANIFEST.json`. Не копируйте поверх клона старую папку `.pio`: PlatformIO пересоздаст её локально.

С 0.23 сборки ESP32 работают и из папки, путь к которой содержит не-ASCII символы (например, кириллицу): скрипт `tools/esp32_relative_map.py` делает путь map-файла линковщика относительным к проекту.

### Проверка состава релизной сборки

С 0.19 даже пустой `platformio.local.ini` помечает сборку как изменённую
(`+dirty`) и запрещает публичную упаковку. Известные переменные `PLATFORMIO_*`,
меняющие исходники, флаги, каталоги или дополнительные скрипты, также запрещены
для релизной упаковки. Альтернативный конфигурационный файл PlatformIO даёт
`+dirty`. Для собственного эксперимента эти возможности остаются доступны;
такая прошивка не должна называться точной сборкой опубликованного коммита.
Проверка охватывает исходники и известные настройки сборки, но не гарантирует
побитовую воспроизводимость внешних toolchain и загруженных зависимостей.

## Целевые сборки

| Плата | Environment | Формат |
|---|---|---|
| T096 FEM ON | `Heltec_t096_companion_radio_ble_femon` | UF2 |
| T114 | `Heltec_t114_companion_radio_ble` | UF2 |
| ProMicro RA62 | `ProMicro_ra62_companion_radio_ble` | UF2 |
| ProMicro / FakeTec V4 без экрана | `SmartUI_ProMicro_headless` | UF2 |
| Heltec V3 OLED | `Heltec_v3_companion_radio_ble_smartui` | merged + update BIN |
| Heltec V4.3 OLED FEM ON | `heltec_v4_3_companion_radio_ble_femon_smartui` | merged + update BIN |
| Wireless Paper FULL | `Heltec_Wireless_Paper_companion_radio_ble_smartui_full` | merged + update BIN |
| Heltec V4 R8 OLED FEM ON | `heltec_v4_r8_companion_radio_ble_femon_smartui` | merged + update BIN |

Для ProMicro/FakeTec V4 с HT-RA62 без дисплея включён `SmartUI_ProMicro_headless`; V4 TFT не входит в релиз. Для V3 нужен новый `Heltec_v3_companion_radio_ble_smartui`: старый environment без `_smartui` сохраняет прежний набор возможностей и не заменяет его. Отдельная compile-only матрица CI проверяет общие display-драйверы; контрольные `Xiao_S3_WIO_companion_radio_ble` и `Heltec_t1_companion_radio_usb` не заявлены как релизные платы.

Heltec T1 остаётся нерелизной контрольной платой. CI использует USB-вариант только для компиляции общего UI/display-бэкенда; USB и BLE companion-конфигурации T1 переведены с `-Ofast` на `-Os` и помещаются в штатный лимит `712704` байта без изменения ExtraFS-разметки. RAK4631 удалён из обязательной beta-матрицы после переполнения нерелизной контрольной сборки; это не дефект заявленных плат и не обещание поддержки RAK4631. Добавление V3 OLED не расширяет поддержку на T1 или RAK4631.

## Сборка UF2

Из корня репозитория:

```powershell
pio run -e Heltec_t096_companion_radio_ble_femon -t create_uf2
pio run -e Heltec_t114_companion_radio_ble -t create_uf2
pio run -e ProMicro_ra62_companion_radio_ble -t create_uf2
pio run -e SmartUI_ProMicro_headless -t create_uf2
```

Не запускайте несколько тяжёлых PlatformIO-сборок одновременно на компьютере с небольшим объёмом RAM. В конце каждой команды должна быть строка `SUCCESS`.

Ожидаемые файлы:

```text
.pio/build/Heltec_t096_companion_radio_ble_femon/firmware.uf2
.pio/build/Heltec_t114_companion_radio_ble/firmware.uf2
.pio/build/ProMicro_ra62_companion_radio_ble/firmware.uf2
.pio/build/SmartUI_ProMicro_headless/firmware.uf2
```

`create_uf2.py` использует family ID `0xADA52840` и преобразует итоговый HEX в UF2.

## Сборка ESP32-S3 BIN

Собирайте последовательно; особенно Wireless Paper безопаснее собирать с `-j 1`:

```powershell
pio run -e Heltec_v3_companion_radio_ble_smartui -t mergebin
pio run -e heltec_v4_3_companion_radio_ble_femon_smartui -t mergebin
pio run -e Heltec_Wireless_Paper_companion_radio_ble_smartui_full -t mergebin -j 1
pio run -e heltec_v4_r8_companion_radio_ble_femon_smartui -t mergebin -j 1
```

Для каждого environment получаются:

```text
.pio/build/<environment>/firmware-merged.bin
.pio/build/<environment>/firmware.bin
```

`firmware-merged.bin` — чистая установка/Web Flasher по адресу `0x00000`. `firmware.bin` — update/application по адресу `0x10000`. Это ESP32 BIN, не UF2. После копирования под публичными именами выполняйте `python tools/validate_release_esp32.py firmware` и `python tools/validate_release_fresh_spiffs.py firmware`. Для V3 дополнительно выполняйте `python tools/validate_release_v3.py firmware`.

Публичные stems `SmartUI 0.25`:

```text
Heltec_V3_UI_0.25
Heltec_V4.3_UI_0.25
Paper_UI_0.25
Heltec_V4_R8_UI_0.25
```

К каждому stem добавляются `-merged.bin` и `-update.bin`.
R8 использует собственный board manifest с `qio_opi` / octal PSRAM 8 МБ и отдельную распиновку; обычный профиль V4.3 R2 не подходит. Релизный OLED-профиль не заменяется upstream-целью R8 без суффикса `_femon_smartui`. [Аппаратные особенности](SUPPORTED_BOARDS_RU.md#heltec-v4-r8-oled-fem-on).
V3 сохраняет штатные GPIO/ADC и не включает GPS/FEM/зуммер. Не подменяйте его
сборкой V4.3 только потому, что дисплеи одинакового размера.

## Сразу писать публичные имена

Переменная `UF2_FILE_PATH` позволяет задать выходное имя. В PowerShell:

```powershell
New-Item -ItemType Directory -Force firmware | Out-Null

$env:UF2_FILE_PATH = Join-Path $PWD 'firmware/T096_UI_0.25.uf2'
pio run -e Heltec_t096_companion_radio_ble_femon -t create_uf2

$env:UF2_FILE_PATH = Join-Path $PWD 'firmware/T114_UI_0.25.uf2'
pio run -e Heltec_t114_companion_radio_ble -t create_uf2

$env:UF2_FILE_PATH = Join-Path $PWD 'firmware/ProMicro_RA62_UI_0.25.uf2'
pio run -e ProMicro_ra62_companion_radio_ble -t create_uf2

$env:UF2_FILE_PATH = Join-Path $PWD 'firmware/ProMicro_FakeTec_RA62_Headless_UI_0.25.uf2'
pio run -e SmartUI_ProMicro_headless -t create_uf2

Remove-Item Env:UF2_FILE_PATH
```

На Linux/macOS:

```bash
mkdir -p firmware
UF2_FILE_PATH="$PWD/firmware/T096_UI_0.25.uf2" \
  pio run -e Heltec_t096_companion_radio_ble_femon -t create_uf2
UF2_FILE_PATH="$PWD/firmware/T114_UI_0.25.uf2" \
  pio run -e Heltec_t114_companion_radio_ble -t create_uf2
UF2_FILE_PATH="$PWD/firmware/ProMicro_RA62_UI_0.25.uf2" \
  pio run -e ProMicro_ra62_companion_radio_ble -t create_uf2
UF2_FILE_PATH="$PWD/firmware/ProMicro_FakeTec_RA62_Headless_UI_0.25.uf2" \
  pio run -e SmartUI_ProMicro_headless -t create_uf2
```

## Контрольные сборки без создания UF2

```powershell
pio run -e Heltec_t096_companion_radio_ble_femon
pio run -e Heltec_t114_companion_radio_ble
pio run -e ProMicro_ra62_companion_radio_ble
pio run -e SmartUI_ProMicro_headless
```

Это проверяет компиляцию и линковку, но для GitHub Release всё равно создавайте UF2 через `-t create_uf2`.

## Генерация checksum-манифестов

Упаковщик SmartUI 0.25 принимает двенадцать прошивок восьми профилей из одного
чистого commit. Укажите новую, ещё не существующую папку:

```powershell
python tools/package_smartui_release.py ../SmartUI_0.25_RELEASE
```

Скрипт берёт файлы из `.pio/build`, проверяет четыре UF2, четыре пары BIN и подготовленную
SPIFFS V3, V4.3, V4 R8 и Paper, создаёт два списка SHA-256, общий `RELEASE-MANIFEST.json` и ZIP семи
плат. Включает HTML/ZIP USB-помощника 2.10 и Developer Kit 0.25; всего 20 assets. Сборка помощника не требует npm или скачивания зависимостей: `python tools/package_usb_helper.py ../USB_Helper`.
Проверки помощника: `node tools/usb-helper/test_core.js` и `python tools/test_usb_helper_package.py`. Нужны PlatformIO tool-mkspiffs 2.230.0 и SDK-конфигурация V3. Для CI
поддерживается `--firmware-dir` с двенадцатью release-named файлами.
Он не прошивает платы и не публикует ничего на GitHub. Существующую папку
не перезаписывает. Исторический addon-упаковщик experimental.1 в новом выпуске
не используется. Упаковщик не меняет прежние релизы и теги.

## От проверенной сборки до публикации

Оба режима упаковки доступны без прав публикации:

- `--channel stable` (по умолчанию) готовит стабильный комплект с целевым `make_latest=true`.
- `--channel prerelease` создаёт отдельный предварительный комплект с `prerelease=true` и `make_latest=false`. Эта команда не публикует даже предрелиз. Публичный workflow 0.25 принимает только стабильный комплект.

Файл примечаний копируется из того же коммита без последующего редактирования. Локальная упаковка записывает в `build.validation` встроенный отчёт валидаторов и `origin=local`, но не выдаёт его за CI. В Actions сохраняются точные `run_id`, `attempt` и ссылка на породивший файлы запуск. Наличие манифеста не заменяет отдельную проверку завершения CI. Прошивки несут короткую метку SHA и дату RadioLib. В чистом Git-клоне время для GCC фиксируется через `SOURCE_DATE_EPOCH` по `git show -s --format=%ct HEAD`, а не по часам машины. Перед повторной сборкой используйте `pio run -e ИМЯ_ЦЕЛИ -t clean`. При смене toolchain или зависимостей побитовое совпадение не гарантируется.

1. При push в ветку `smartui-0.25` или ручном вызове с выключенной проверкой черновика CI дважды собирает каждый профиль в том же окружении, сравнивает образы, проверяет прошивки, тесты и симуляторы. Для допуска нужны успешный `Required public release gate` и `smartui-public-release` именно этого запуска. Сверьте SHA, run ID и номер попытки:

```bash
python tools/verify_smartui_release.py ../SmartUI_0.25_RELEASE --require-archive --commit FULL_SHA --run-id RUN_ID --attempt ATTEMPT
```

2. Ветка и SHA должны совпадать с принятыми исходниками и манифестом. Проверьте отсутствие тега, страницы и черновика `smartui-0.25` с учётной записью, которой видны черновики. Если имя занято, остановитесь. Уполномоченный сопровождающий создаёт **один новый черновик** в GitHub Releases, выбирает новый тег `smartui-0.25` и проверенную цель, заголовок `Smart UI 0.25`, точный текст `RELEASE_NOTES_SmartUI_0.25_RU.md` и 20 файлов комплекта. Оставьте предварительный выпуск выключенным. Сохраните черновик без публикации. Не добавляйте к нему автоматически сгенерированные заметки.
3. В `smartui-ci.yml` на **ветке smartui-0.25** прежнее имя входа `publish_experimental=true` сохранено для совместимости с формой GitHub. Теперь это только чтение существующего черновика, **не публикация**. В `expected_release_commit` укажите `ПОЛНЫЙ_SHA:RUN_ID:НОМЕР_ПОПЫТКИ` без пробелов. Это другой запуск, он использует принятый комплект без пересборки и ничего не записывает в репозиторий. На старых ветках смысл входов другой: не запускайте их для 0.25.
4. Если встроенному токену не виден черновик, автоматическая проверка останавливается. Это не доказывает отсутствие черновика. Не меняйте разрешения и не создавайте второй черновик. Сопровождающий с уже имеющимся доступом может проверить снимки GitHub API: `GET /repos/YaziAranea/MeshCore/releases/ID` и `GET /repos/YaziAranea/MeshCore/git/ref/heads/smartui-0.25`. Сохраните только JSON этих двух ответов вне дерева исходников. Проверьте, что это единственный черновик с таким именем, тег всё ещё свободен, а run/attempt завершился успешно в этом репозитории на этой ветке.

```bash
python tools/verify_smartui_release.py ../SmartUI_0.25_RELEASE --require-archive --commit FULL_SHA --run-id RUN_ID --attempt ATTEMPT --remote ../draft.json --target-ref ../branch.json
```

5. Перед первой публикацией проверьте, что цель не сдвинулась и все 20 файлов совпали по именам, размерам и SHA-256 с проверенным комплектом. При расхождении остановитесь. Только после приёмки выберите стабильный Latest и опубликуйте **тот же черновик** через GitHub. Повторите сверку с `--published`, свежим снимком страницы и `--target-ref` для `git/ref/tags/smartui-0.25`. Отдельно убедитесь, что `releases/latest` указывает на этот тег. Не перемещайте тег и не перезаписывайте существующие выпуски.

Причина разделения: [ограничения встроенного токена при изменении workflow](https://docs.github.com/en/rest/releases/releases#create-a-release) и [видимость черновиков](https://docs.github.com/en/rest/releases/releases#list-releases). CI не создаёт тегов, страниц и черновиков.

## UI QA

SmartUI использует особые модели дисплеев. Для изменений интерфейса нельзя подменять их обычным условным шрифтом:

- T096: 160×80, реальные glyph bitmap и `xAdvance`, threshold 104;
- T114: logical 128×64 → physical 240×135, scale `1.875 × 2.109375`, `Y_OFFSET=1`, threshold 92;
- ProMicro: 128×64, реальные массивы `Utf8Cyrillic5x7.h`, пять spacing styles.
- V3 OLED: 128×64, тот же реальный компактный драйвер и пять стилей; отдельная матрица без GPS/FEM/зуммера, не подмена GPS-сценой V4.3.
- V4.3 OLED: та же реальная OLED glyph-table, но отдельная GPS/mute/battery матрица.
- Wireless Paper: физические 250×122, 1-bit, реальные пять E213 renderer-profile и e-paper clipping.

Базовые инструменты UI QA:

```powershell
python tools/audit_smartui_ps17_contract.py
python tools/test_important_notify_v4.py
python tools/test_notify_pins_v4.py
python tools/test_board_led_control_v5.py
python tools/test_board_led_ui_v5.py
python tools/test_splash_brand.py
python tools/simulate_smartui_ps17_qa.py
python tools/simulate_v4_3_oled_qa.py
python tools/simulate_wireless_paper_ps17_qa.py
```

Для симулятора и шрифтового инструментария установите зафиксированные версии Pillow и fonttools:

```powershell
python -m pip install -r requirements-qa.txt
```

После изменения UI пересоздайте публичную галерею и новые QA-матрицы:

```powershell
python tools/generate_docs_assets.py
```

Результат записывается в `docs/assets/ui/` и `docs/assets/qa/`. Генератор сам вызывает V4.3 и Wireless Paper симуляторы, поэтому отдельное ручное копирование/переименование PNG не требуется.

При изменении UI проверьте не только отсутствие выхода за framebuffer, но и реальные фотографии платы. Симуляция — защита от регрессий, не замена железа.

Проверки каждого выпуска фиксируйте отдельно в release notes и прикладывайте вывод текущего CI-run. Результаты `v2.1.0-dev.1` сохранены в [исторических примечаниях](../RELEASE_NOTES_v2.1.0-dev.1_RU.md) и не считаются проверкой нового исходного кода.

## Проверки перед релизом

1. Все четыре `create_uf2` и нужные ESP32 `mergebin` завершились `SUCCESS`.
2. Каждый UF2 и обе части каждой ESP32-пары существуют и имеют ненулевой размер.
3. Сгенерированы оба новых манифеста: `SHA256SUMS.txt` для UF2 и `SHA256SUMS-ESP32.txt` для BIN; старые манифесты не копировались автоматически.
4. Пройдены статический аудит и симуляция.
5. В исходниках и документации нет абсолютных путей пользователя, токенов, приватных ключей, координат и дампов.
6. `git status --short` содержит только намеренные файлы.
7. `git diff --check` не сообщает об ошибках пробелов.
8. `validate_release_uf2.py`, `validate_release_esp32.py` и V3-специфичный `validate_release_v3.py` прошли без ошибок.
9. Тег и Release создаются только после этих проверок и нужной аппаратной проверки.

## Размеры текущего выпуска

Исправленные nRF52-сборки V5 используют `SMARTUI_NRF52_LED_GATE=1` и
`-Wl,--wrap=ledOn`: библиотечный индикатор flash подчиняется общему выключателю.
CI проверяет настоящий `flash_cache.c` вместе с обработчиком и отдельно
разбирает ARM ELF, доказывая вызов `__wrap_ledOn` из `flash_cache_flush`.
Пакеты framework не редактируются, операции erase/program не заменяются.

SmartUI 0.25 публикуется отдельным тегом и Release; выпуски 0.20–0.24 сохраняются.
Размеры файлов SmartUI 0.25 берите из `RELEASE-MANIFEST.json` того же выпуска, расход RAM/flash — из финального отчёта линковщика соответствующего CI-run. Исторические размеры beta.2 сохранены в [её примечаниях](../RELEASE_NOTES_v2.1.0-beta.2_RU.md) и не являются измерением 0.25. Число изменённых байт исходников не равно изменению бинарника: код и выравнивание тоже меняются.

## Стабильный baseline: размеры v2.0.0-rc1

Локальная финальная сборка от 2026-08-21 дала:

| Цель | RAM | Flash |
|---|---:|---:|
| T096 FEM ON | 150092 / 235520 байт (63,7%) | 554412 / 712704 байт (77,8%) |
| T114 | 151508 / 235520 байт (64,3%) | 556120 / 712704 байт (78,0%) |
| ProMicro RA62 | 147996 / 235520 байт (62,8%) | 664104 / 712704 байт (93,2%) |

T096 собирается с целевым `-Os`, сохраняя область extra-FS и все заявленные шрифты. Из трёх nRF52-целей RC наиболее близка к пределу flash ProMicro; после любых функциональных изменений её размер нужно проверять заново.
