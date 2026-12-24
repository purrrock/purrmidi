# Review PurrMidi 1.0.5

Разбор дерева на коммите `a6c006c` (репозиторий [purrrock/purrmidi](https://github.com/purrrock/purrmidi)). Смотрелся свой код (`Engine/`, `Platform/`, `Core/Src/main.c`, Windows-сборка, тесты и CI). HAL, CMSIS и сторонние библиотеки не рецензировались.

Патч к этому review: `purrmidi-review-fixes.patch`.

## Итог

Прошивка уже собрана как система, а не как демка CubeMX: рендер в PendSV, контракт XIP, карта SRAM/MPU, watchdog от живого звука, хост-тесты, ASan и сборка Release в CI. Блокеров уровня «порча флеша, гонка XIP, зависание USB» в своём коде нет.

Ниже четыре дефекта, которые патч закрывает. Документ описывает, что было не так и что именно меняется.

## 1. Экран и светодиод расходятся со звуком

**Где:** `Core/Src/main.c` (список `active_notes`), `Engine/synth/synth_engine.cpp` (`all_notes_off`, CC120, `activate()`).

Индикация нот, аккорда, педали и светодиод PE3 обновлялись только на Note On/Off и CC64. Движок при этом гасит голоса в трёх других случаях:

- CC123 All Notes Off отпускает все учтённые ноты и снимает педаль;
- CC120 All Sound Off обнуляет `g_held` и быстро гасит голоса;
- смена движка вызывает `Init()` и `held_clear()`.

После любого из этих сообщений звук уже тихий, а на дисплее остаётся аккорд, надпись SUSTAIN и горящий светодиод. Смена пресета SoundFont внутри того же движка ноты не сбрасывает — её трогать нельзя.

**Патч:** `Notes_ClearIndicator()` сбрасывает список нот, sustain и PE3.

- Вызывается на CC120 и CC123.
- Вызывается на Program Change, только если `SynthEngine_GetCurrent()` изменился.
- Тот же сброс при отключении USB (раньше те же пять строк были написаны на месте).

## 2. Acquire-барьер MSVC стоит не с той стороны

**Где:** `Engine/midi/midi_queue.c`, `Engine/audio/audio_halves.c`.

Ветка GCC использует `__atomic_load_n(..., __ATOMIC_ACQUIRE)`. Ветка MSVC была такой:

```c
#define Q_LOAD_ACQUIRE(p)  (_ReadWriteBarrier(), *(p))
```

Барьер выполнялся до чтения. Acquire — это сначала load индекса, потом барьер, чтобы копирование слота очереди не поднялось выше публикации `head`/`pending`. Release-store (барьер, затем запись) был правильный и не менялся.

На плате этот путь не собирается (arm-none-eabi-gcc). На Windows производитель MIDI-очереди — callback RtMidi, потребитель — главный цикл (`Platform/windows/midi_input.cpp`, `Platform/windows/main_win.cpp`). Компилятор MSVC имеет право прочитать слот раньше, чем увидит новый индекс: редкий старый MIDI-ивент, не порча памяти.

Заголовок `midi_queue.h` дополнительно писал, что производитель — USB-прерывание. На плате и Push, и Pop идут из главного цикла. Чужой поток есть только у Windows.

**Патч:** `q_load_acquire` / `ah_load_acquire` читают значение и только потом вызывают `_ReadWriteBarrier()`. Комментарий в `midi_queue.h` описывает реальные потоки.

## 3. Подсказка Windows-сборки врёт про номера программ

**Где:** `Platform/windows/main_win.cpp` (строка при старте плеера).

Было: `0=epiano, 1=pluck, 2=lead, 3=organ, 4=soundfont`.

В `synth_engine.h` программа 4 — Violin, SoundFont начинается с 5. Таблица в README верная, строка в консоли — нет.

**Патч:** `0=epiano, 1=pluck, 2=lead, 3=organ, 4=violin, 5+=soundfont, 127=next`.

## 4. Смена пресета SoundFont молча теряется

**Где:** `SoundFontSynth_SelectPreset()` в `Engine/synth/soundfont_synth.cpp`.

Функция писала `g_preset_requested` и клала `EV_PROGRAM` через `NoteInput::Soft()`. Soft при занятой «обычной» части FIFO событие выбрасывает и не запускает recovery. Диспетчер уже считает программу сменённой (`g_sf_preset` в `synth_engine.cpp`), экран показывает новое имя, TinySoundFont остаётся на старом пресете.

Применять пресет в начале блока нельзя: в очереди ещё могут лежать ноты, сыгранные до Program Change.

**Патч:**

- запись `g_preset_requested` стала release, чтение в аудиоконтексте — acquire;
- после разбора очереди, и только если FIFO пуст, а `g_preset_requested != g_preset_applied`, пресет применяется тем же `apply_event(EV_PROGRAM)`.

Пока в очереди есть отложенный Note On, догон не выполняется, порядок событий сохраняется. Если Soft событие всё-таки поставил, `g_preset_applied` совпадёт с запросом и повторного вызова нет.

## В патч не входило

Это расхождения текста, не поведение прибора:

| Место | Текст | Код |
| --- | --- | --- |
| `Engine/synth/synth_engine.h` | без банка остаётся программа 7; pitch bend только у E-Piano и Violin | слот SoundFont — программа 5 (на дисплее 06); pitch bend есть у всех шести движков |
| `ROADMAP.md` | реверберацию ещё надо замерить на плате | эффект, защита по времени и тесты уже в дереве; замера на железе в репозитории нет |
| `Middlewares/Third_Party/TinySoundFont/tsf.h` | `Modulators (TODO)` | модуляторы SF2 не звучат; CC1 у SoundFont делается своим вибрато |

## Как применить

Из корня клона:

```bash
git apply purrmidi-review-fixes.patch
```

Патч не прогонялся на плате и не собирался MSVC. Ветка GCC у `midi_queue.c` / `audio_halves.c` не менялась. Догон пресета не делает ничего, пока `g_preset_requested == g_preset_applied`, поэтому golden-тесты движков не должны разъехаться.
