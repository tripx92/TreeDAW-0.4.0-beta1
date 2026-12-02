package com.minidaw.app

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay

/** Режим подсказок ("?"): нажатие на кнопку или ручку ничего не меняет, а показывает карточку с описанием. */
object Help {
    var on by mutableStateOf(false)
    var card by mutableStateOf<String?>(null)
    private var stamp by mutableIntStateOf(0)
    val version get() = stamp

    private val dict = mapOf(
        "☰" to "Меню проекта: новая сессия, открыть/сохранить JSON, экспорт WAV, Bounce.",
        "Tap" to "TAP: темп считается по среднему интервалу последних нажатий. Диапазон 20-300 BPM.",
        "♩" to "Метроном (Click): акцентированный клик на каждую долю. Включается только для прослушивания, в экспорт не попадает.",
        "■" to "Stop: остановка транспорта. Двойное нажатие возвращает на 1.1.1.",
        "●" to "Запись: в верхней панели - Global Record (запись действий в Arrangement); на дорожке - Arm (готовность записи с микрофона / входа).",
        "ALT" to "ALT-запуск: клип стартует в режиме Synced (с текущей фазы такта) и не сбивает сетку других дорожек.",
        "Capture" to "Capture: сохранить играющие клипы в новую сцену.",
        "Stop All" to "Остановить все клипы (по текущему квантованию).",
        "Limiter" to "Master Limiter: защита от цифрового клиппинга на выходе. Включён - громкость не превысит 0 dBFS.",
        "A" to "Crossfader Assign A: дорожка слышна, когда кроссфейдер смещён к A. Для Send - это Return A (Reverb).",
        "–" to "Crossfader Assign: дорожка вне кроссфейдера (звучит всегда).",
        "B" to "Crossfader Assign B: дорожка слышна, когда кроссфейдер смещён к B. Для Send - это Return B (Delay).",
        "S" to "Solo: слушать только эту дорожку. Диапазон: вкл / выкл.",
        "In" to "Monitor In: вход (микрофон) всегда слышен на этой дорожке. Осторожно: возможна обратная связь с динамиком.",
        "Auto" to "Monitor Auto: вход слышен только когда дорожка вооружена (Arm).",
        "Off" to "Monitor Off: вход не слышен. Запись при этом работает.",
        "Files…" to "Выбрать аудиофайлы через системный проводник (Downloads, SD). Затем ▶ - прослушать, Load - в выбранный слот.",
        "Folder…" to "Открыть папку целиком и ходить по подпапкам.",
        "+Audio" to "Добавить аудио-дорожку (до 128).", "+MIDI" to "Добавить MIDI/инструментальную дорожку.", "+Group" to "Добавить групповую дорожку.",
        "+ scene" to "Добавить сцену (сцен может быть до 128).",
        "SES" to "Вид SESSION: сетка клипов.", "ARR" to "Вид ARRANGE: линейная аранжировка и автоматизация.",
        "CLP" to "Вид CLIP/WARP: волна клипа, маркеры, Warp.", "MIX" to "Вид MIXER: микшер, эффекты.", "COD" to "Вид SYNTH/CODE: инструменты и Strudel-код.",
        "BRW" to "Браузер файлов слева.", "DEV" to "Нижняя панель Info / Device.", "I/O" to "Секция входа/выхода под сеткой.",
        "SND" to "Показать посылы Send A / B.", "XF" to "Показать кроссфейдер.", "VOL" to "Показать фейдеры громкости.",
        "TEL" to "Телеметрия: спектр, LUFS, векторскоп. Анализаторы считаются только пока панель открыта (экономит CPU).",
        "LOCK" to "Scale Lock: новые и перетаскиваемые ноты притягиваются к ближайшей ноте выбранной гаммы (по умолчанию F minor). Выключите для хроматики.",
        "FIT" to "Подогнать все ноты клипа под гамму: нота вне лада сдвигается к ближайшей ноте гаммы.",
        "Clear" to "Очистить список выбранных файлов."
    )

    fun describe(key: String): String = dict[key] ?: when {
        key.toIntOrNull() != null -> "Номер дорожки = Track Activator: нажатие включает/выключает (Mute) дорожку."
        else -> "Кнопка «$key»."
    }

    fun show(text: String) { card = text; stamp++ }
}

/** Плашка внизу: подсказка, живое значение ручки или сообщение об ошибке. */
@Composable
fun HelpOverlay(ui: UiState) {
    val ui_msg = ui.message
    LaunchedEffect(Help.version) { if (Help.card != null) { delay(if (Help.on) 7000 else 1500); Help.card = null } }
    LaunchedEffect(ui_msg) { if (ui_msg != null) { delay(4500); if (ui.message == ui_msg) ui.message = null } }
    val text = Help.card ?: ui_msg
    Box(Modifier.fillMaxSize()) {
        if (text != null) Box(Modifier.align(Alignment.BottomCenter).padding(bottom = 28.dp).widthIn(max = 520.dp).background(Pal.panel).border(1.dp, if (Help.card != null) Pal.orange else Pal.red).padding(horizontal = 12.dp, vertical = 8.dp)) {
            Text(text, color = Pal.text, fontSize = 12.sp)
        }
    }
}
