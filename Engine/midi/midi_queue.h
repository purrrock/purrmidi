#ifndef MIDI_QUEUE_H
#define MIDI_QUEUE_H

#include <stdint.h>
#include <stdbool.h>
#include "midi_event.h"

/**
 * @file    midi_queue.h
 * @brief   Потокобезопасная кольцевая очередь MIDI-событий (SPSC lock-free FIFO).
 *
 * SPSC lock-free FIFO: один производитель и один потребитель.
 * Прошивка: Push (приём USB Host, кнопка K1) и Pop вызываются из главного цикла, это один поток.
 * Windows: производитель — callback RtMidi (чужой поток), потребитель — главный цикл.
 */

/** Инициализация кольцевого буфера очереди. */
void MIDI_Queue_Init(void);

/**
 * Помещение события в очередь.
 * @param event Указатель на помещаемое MIDI-событие.
 * @return true — событие успешно добавлено; false — очередь переполнена.
 */
bool MIDI_Queue_Push(const MIDI_Event_t *event);

/**
 * Извлечение события из очереди.
 * @param event Указатель на структуру для сохранения извлечённого события.
 * @return true — событие успешно извлечено; false — очередь пуста.
 */
bool MIDI_Queue_Pop(MIDI_Event_t *event);

/** Возвращает суммарное количество потерянных событий из-за переполнения. */
uint32_t MIDI_Queue_GetOverrunCount(void);

#endif /* MIDI_QUEUE_H */
