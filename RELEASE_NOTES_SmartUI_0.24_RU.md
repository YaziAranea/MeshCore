# Smart UI 0.24 — сохранность списка каналов

Исправлено восстановление каналов после сбоя записи. Прошивка больше не назначает промежуточный файл новой транзакции рабочим списком. Перед заменой сравнивает длину и CRC записанных данных, приоритет отдаёт целой основной или резервной копии. Формат существующих каналов не менялся. Исторический временный файл используется только при отсутствии других валидных копий.

Проверка без железа: аварии при открытии, короткой записи, повреждении байта той же длины и замене файла; пустой незавершённый файл не подменяет целую копию. Обновление с сохранением ключей и данных по-прежнему требует правильного файла своей платы: для ESP32 выбирать update.bin, не merged.bin. Физическое обновление не выполнялось.

## English
Makes channel-list saves recoverable after interrupted writes. New staging files are never treated as committed data, and length plus CRC are checked before replacement. Existing channel-file format is preserved.

## Deutsch
Unterbrochene Schreibvorgänge beschädigen die Wiederherstellung der Kanalliste nicht mehr auf die bisherige Weise. Temporäre Schreibdateien werden nicht als Commit behandelt; Länge und CRC werden vor dem Ersetzen geprüft. Das bestehende Kanalformat bleibt erhalten.
