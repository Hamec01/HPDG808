# HPDG 808 Serum Import Standalone

## Запуск отдельной сборки

Windows x64. Запустите HPDG 808 Serum Import.exe из Releases/HPDG 808 Serum Import Standalone 1.2.0. Архив — Releases/HPDG 808 Serum Import 1.2.0 Win64.zip. Соседняя папка serum-import содержит конвертер и его Python, cbor2 и zstandard. Распаковывайте или переносите папку целиком.

В инструменте откройте Sound Library кнопкой текущего пресета. Нажмите Import Serum и выберите файлы .fxp / .SerumPreset или папку. После импорта откроется My presets. Кнопка Show report показывает файл с результатами преобразования и причинами пропусков. Повторный импорт создаёт новый файл при совпадении имени.

Пресеты и отчёты этой сборки хранятся в Documents/HamloProd/Bass808 Serum Presets, WAV — в Documents/HamloProd/Bass808 Serum Exports. JUCE использует отдельное имя приложения для настроек аудио и состояния. Опция HPDG808_BUILD_SERUM_IMPORT добавляет отдельную цель HPDG808Serum_Standalone и по умолчанию выключена. Серум-вариант собирается только как Standalone.

## Сборка

В PowerShell из корня E:/HamloProd VST/HPDG808.

    python -m venv "$env:TEMP\hpdg808-serum-build"
    $serumPython = "$env:TEMP\hpdg808-serum-build\Scripts\python.exe"
    & $serumPython -m pip install -r tools/requirements-serum.txt "pyinstaller>=6,<7"
    cmake -S . -B build/serum -DHPDG808_BUILD_SERUM_IMPORT=ON "-DPython3_EXECUTABLE=$serumPython"
    cmake --build build/serum --config Release --target HPDG808Serum_Standalone --parallel 4

Портативная папка сборки находится в build/serum/HPDG808Serum_artefacts/Release/Standalone. Пользовательский Python для запуска готовой сборки не требуется.

## Текущее состояние

Ветка публикации codex/hpdg808-serum-import создана от darktrap-metro на edfd636. Портативный архив и проверка интерфейса относятся к исходной сборке на базе 71191ed с изменениями Serum Import. Серум-сборка добавлена в CMakeLists.txt, действия интерфейса — в Bass808Editor и BassPresetBrowser, раздельные папки — в BassSettingsIO.cpp и BassExport.cpp. tools/serum_to_hpdg808.py дополнен выбором нескольких путей и записью в плоскую библиотеку.

## Проверка перед публикацией

На базе edfd636 CLI повторно обработал смешанную папку, создал два .hpbass из Serum 1 и Serum 2 и записал ошибку для повреждённого файла.

## Проверка Standalone

Архив проверен zipfile.testzip. SHA-256 cccca3c4cafa16f381070c0beb762e967b642970a529c0e461d1245434b4628c. Активных задач нет.

- Release собран целью HPDG808Serum_Standalone. В файле проекта отдельной сборки включён HPDG808_SERUM_IMPORT и выключен JucePlugin_Build_VST3. Обычная цель HPDG808 не получала HPDG808_SERUM_IMPORT.
- В окне Sound Library команда Import a Serum folder обработала папку с реальными .fxp и .SerumPreset и повреждённым .SerumPreset. Интерфейс показал 2 в My presets и 1 пропущенный файл. JSON и оба .hpbass записались только в библиотеку Serum-версии.
- Упакованный converter проверен с PATH без Python. Два реальных файла преобразовались, повреждённый появился в JSON как ошибка. В отдельном прогоне повторный импорт создал новые имена без перезаписи.
- ctest --test-dir build/dancefloor -C Release --output-on-failure -R "HPDG808_(PresetBrowser|Wavetable)" — 2 из 2.
- Два тестовых .hpbass и тестовый отчёт оставлены в отдельной библиотеке. Первую проверочную сборку не заменяют поверх запущенного окна. Итоговое приложение находится в указанной выше портативной папке и ZIP.

Для обычной пересборки и упаковки рекомендован medium. Для следующего этапа сверки параметров и звучания — Astra xhigh.

## Исходный CLI и проверка преобразования

## Как запустить

Из репозитория E:/HamloProd VST/HPDG808 в PowerShell.

    python -m venv .venv
    .\.venv\Scripts\python.exe -m pip install -r tools/requirements-serum.txt
    .\.venv\Scripts\python.exe tools/serum_to_hpdg808.py "D:\Serum\Presets" --out "D:\Converted HPDG808"

Вместо входной папки можно указать один .fxp или .SerumPreset. Для .fxp хватает стандартной библиотеки Python 3.11. При обходе папки CLI сохраняет вложенность. В корне выходной папки появляется serum-report.json с параметрами HPDG808, замечаниями и ошибками каждого файла. Если часть пресетов пропущена из-за ошибок, CLI возвращает код 1 и выдаёт результаты для остальных. Для добавления новых пресетов в тот же каталог задайте новый путь через --report. Для замены существующих файлов используйте --overwrite.

Чтобы увидеть выбранные результаты в пользовательском браузере HPDG808, положите файлы .hpbass непосредственно в Documents/HamloProd/Bass808 Presets. Браузер ищет пресеты в корне этой папки.

## Что поддержано

Команда читает .fxp с VST2-контейнером и zlib, а также .SerumPreset с XferJson, zstd и CBOR. Записывает XML .hpbass для движка Advanced. Переводит базовые формы осцилляторов, строй, уровни, pan, unison, ADSR, glide, некоторые фильтры и однополярные маршруты Env 1–3 на высоту тона. Для исходного уровня применён запас 6 дБ и включён штатный лимитер HPDG808. Эти настройки выбраны после контрольного рендера сложного Serum 2 пресета с пиками выше 0 dBFS.

Неподдерживаемые wavetable заменяются saw с записью в отчёте. Warp, шумовые и сэмплерные осцилляторы, эффекты, часть фильтров и модуляций пропускаются. HPDG808 воспроизводит бас монофонически. Если в результате отсутствуют осцилляторы с ненулевым уровнем, CLI выдаёт ошибку для этого пресета. В частности, Serum 1 PR 808 Kick Circuit [SD] поднимает уровень осциллятора модуляцией и сейчас пропускается.

## Состояние этапа

Исходная проверка CLI выполнена на базе коммита 71191ed ветки neurofunk-p1.

Парсер проверен на трёх локальных 808 из Serum 1, трёх публичных файлах Serum 2 и производном тесте Serum 2 с явными полями glide, фильтра и модуляции pitch. Также проверены повреждённый zstd, совпадающие имена файлов разных форматов и повторный запуск с существующим отчётом.


- cmake --build build/dancefloor --config Release --target HPDG_Bass808Snapshot --parallel 4 — собрано из текущих исходников. Старый exe от 1 декабря выдавал одинаковый звук для разных строк с @path и не подходит для проверки загрузки.
- HPDG_Bass808Snapshot --adv-render <spec.txt> <out> 120 — семь .hpbass дали 7 стерео WAV 48 кГц, из них 6 различаются по данным. Два файла Serum 2 имели одинаковый набор переносимых настроек. Пики от −5,69 до −0,22 dBFS. Отдельная строка с несуществующим .hpbass вернула ошибку загрузки.
- ctest --test-dir build/dancefloor -C Release --output-on-failure -R "HPDG808_(PresetBrowser|Wavetable)" — 2 из 2.
- Дополнительная пакетная проверка в стандартном Python 3.11 — 20 локальных Serum 1 808 создали .hpbass, для всех записаны замечания о приближениях.
- Тестовые файлы, отчёт и метрики лежат во временной папке %TEMP%/hpdg808-serum-verify-r5nloss9 в каталогах checked и checked-render. Исходный звук Serum для A/B на этом этапе не рендерился. Активных задач нет.
Форматы и параметры сверены с [заметками по Serum 1](https://gist.github.com/0xdevalias/135a18e979ac8e302ebbc700a50a8d74), [описанием Serum 2](https://github.com/KennethWussmann/serum-preset-packager) и [исследованием параметров](https://github.com/btesser/serum2vital/blob/main/docs/FORMATS.md).

## Следующий этап

Подобрать собственные тестовые 808 Serum 2 с чистым синусом, коротким pitch drop, legato и пользовательской wavetable. Сравнить Serum и HPDG808 на одинаковых нотах, velocity и темпе. Проверить реальные кривые громкости, фазы и спад высоты. Затем по потребностям реальных пресетов расширить импорт wavetable и модуляции уровня, которую использует PR 808 Kick Circuit [SD]. Для калибровки DSP рекомендован Astra xhigh.

Продолжение — «По docs/NEXT_STAGE.md сделай A/B-калибровку Serum 2 → HPDG808 на простых 808 и проверь, какие недостающие функции важнее для нашей библиотеки».
