# TreeDAW

Мобильная/десктопная DAW: сессионный запуск клипов + модульная система и Next Actions + Strudel-подобный live-coding + линейный Arrangement.
Единое C++20-ядро (без Android-заголовков) собирается как **Android APK** (JNI + Oboe + Jetpack Compose) и как **Desktop Linux** (miniaudio + Dear ImGui).

## Состав
| Часть | Файлы |
|---|---|
| Ядро (общее) | `app/src/main/cpp/{DSP.h, Effects.h, Instruments.h, Engine.h, Engine.cpp, EngineAudio.cpp, EngineRender.cpp, Arrangement.cpp, Analyzer.h, Stems.h, Strudel.h, Demo.cpp}` |
| Android | `native-lib.cpp` (JNI + Oboe), `app/src/main/java/com/minidaw/app/*.kt`, Gradle, `.github/workflows/build-apk.yml` |
| Desktop | `desktop/CMakeLists.txt`, `desktop/main.cpp` |

## Сборка APK
Залейте репозиторий на GitHub: Actions → *Build TreeDAW APK* → артефакт `TreeDAW-debug-apk` (`app-debug.apk`).
Локально: `gradle wrapper && ./gradlew assembleDebug`. ABI: arm64-v8a (Xperia 5 II, Galaxy A24).

## Сборка для Ubuntu
```
sudo apt install build-essential cmake libglfw3-dev libgl1-mesa-dev libasound2-dev
cmake -S desktop -B build-desktop -DTREEDAW_GUI=ON && cmake --build build-desktop -j
./build-desktop/treedaw                      # окно ImGui + звук
./build-desktop/treedaw --render out.wav --bars 8 --bits 32     # офлайн-рендер демо-сета
./build-desktop/treedaw --strudel 'note("c3 e3 g3").s("sawtooth")'
```
Без `-DTREEDAW_GUI=ON` запускается консольный режим (`play`, `scene N`, `eval T S <код>`).

## Strudel-движок (в слоте клипа)
`s("bd*2 [hh oh] sn <hh cp>")`, `note("c3 e3 g3")`, `n("0 3 7")`; мини-нотация `[ ] < > * / ~ ! @ ? (k,n)`;
методы `.fast .slow .rev .add .gain .lpf(x | sine.range(a,b)) .hpf .s("sawtooth|square|sine|fm|wavetable|pluck|drums") .every(n,"rev")`.
Барабаны: `bd sn hh oh cp rm cy sh fx lt mt ht cb`. 1 цикл = 4 доли. Паттерн компилируется в MIDI-клип, шаги подсвечиваются по позиции в тексте.

## Звук, ввод и диагностика
* Вывод Oboe: Shared, буфер 4 burst + LatencyTuner. Микрофон/интерфейс открывается только при Arm или Monitor = In и закрывается, когда они не нужны.
* Анализаторы (панель TEL) считаются только пока она открыта; по умолчанию панель закрыта. Опрос движка ~30 Гц.
* Тема по умолчанию - серая в стиле Ableton Live 11 (панели #8F8F8F/#AAAAAA, яркие заголовки дорожек, Return A/B и Master); меню ☰ → Theme переключает на Sci-Fi HUD. Панель анализаторов (TEL) всегда тёмная.
* Кнопка **?** - режим подсказок: нажатие на кнопку или ручку показывает описание; при вращении ручки показывается её значение, двойной тап/долгое нажатие - сброс.
* Падение Kotlin сохраняется в crash.txt и при следующем запуске копируется в буфер обмена. Падения нативного кода: `adb logcat -b crash`.
* Файлы: кнопка Files... (системный проводник, несколько файлов) и Folder... (дерево папок). Разрешение MANAGE_EXTERNAL_STORAGE не используется.

## Честные ограничения
* Экран зафиксирован в альбомной ориентации (sensorLandscape); портретная раскладка и сетка 6x6 с банками дорожек не реализованы.
* **Split Stems** — DSP-разделение (HPSS + бас по частоте + центр стерео), а не нейросеть; сумма стэмов равна исходнику, но вокал/драмс разделяются приблизительно.
* Desktop-GUI и miniaudio скачиваются при конфигурации (нужен интернет); Android-UI на Kotlin проверен только вручную по коду — первая сборка на GitHub Actions может потребовать мелких правок.
* Ядро проверено хост-тестами (микс 128 дорожек, экспорт/бонс, арранжировка, анализатор, стэмы, Strudel).

## Авторство и товарные знаки
Код оригинальный. Названия Ableton, Live, Bitwig, Strudel/TidalCycles — товарные знаки или проекты их владельцев; TreeDAW с ними не связан и не одобрен ими.
Используются идеи рабочих процессов (запуск клипов, квантование, модуляторы, мини-нотация), без использования чужого кода, звуков и графики.
Сторонние компоненты: Google Oboe (Apache-2.0), miniaudio (public domain / MIT-0), Dear ImGui (MIT), AndroidX/Compose (Apache-2.0).

## Благодарности и лицензии
Идеи отдельных возможностей (виды Arrangement / Session / Modular, граф модуляции, история версий, C ABI между движком и интерфейсом) вдохновлены публичным описанием проекта [Nota](https://github.com/nota-daw/nota) (AGPL-3.0). Код Nota не использовался и не копировался, всё реализовано независимо. Ableton Live - торговая марка Ableton AG; здесь лишь схожая компоновка интерфейса, проект не связан с Ableton. Strudel - проект сообщества TidalCycles; здесь собственная реализация мини-нотации.

## Репозиторий: чего не вставлять в файлы
Файл `.github/workflows/build-apk.yml` должен содержать только YAML. Текст `AndroidManifest.xml` в конце него делает workflow невалидным (yaml error), а namespace манифеста обязан быть `http://schemas.android.com/apk/res/android`.


## Теория
Модуль Harmony и теоретические уроки опираются на общеизвестную теорию тональной гармонии; тематический ориентир - M. Hewitt, "Harmony for Computer Musicians". Текст и примеры книги в проекте не используются.
