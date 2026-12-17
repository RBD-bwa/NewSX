## NewSX v1.3.0 — Новостной клиент и фоновые уведомления для Nintendo Switch
**Автор:** P747 (RBD-bwa)

Полноценный двуязычный (RU / EN) RSS-клиент и фоновый системный модуль (`sysmodule`) для прошитых консолей Nintendo Switch (Atmosphère).

### Возможности:
* **5 тематических рубрик (RU и EN):** Политика, Игры, Техника, Медицина, Обновления.
* **Чтение статей с картинками:** загрузка превью и изображений прямо внутри приложения.
* **Фоновый мониторинг (`NewSX Notify`):** проверка всех выбранных рубрик каждые 90 секунд в главном меню и поверх игр.
* **Синхронный отклик:** одновременный запуск звука, светодиода кнопки `HOME` (в беспроводном режиме и доке) и вибрации **HD Rumble** (6 режимов: Быстрый клик 60мс, Двойной импульс, Долгая волна 1.2с, Тройной стук, Мягкий пульс, Без вибрации).
* **Единые настройки:** все параметры сохраняются на SD-карту (`sdmc:/config/NewSX/config.ini`) и автоматически применяются в фоне.

### Установка:
1. Скачайте архив **`NewSX-Pack.zip`** со страницы [Releases](../../releases) и распакуйте его.
2. Скопируйте папки **`atmosphere`** и **`switch`** в корень SD-карты вашей Nintendo Switch с заменой файлов.
3. Перезагрузите консоль (фоновый модуль запустится автоматически благодаря `boot2.flag`) или включите **`NewSX Notify`** вручную через **Ultrahand -> Sysmodules**.
4. Запустите **NewSX** из меню Homebrew (`R` + запуск любой игры или через Альбом).

---

## NewSX v1.3.0 — News Client & Background Notifications for Nintendo Switch
**Author:** P747 (RBD-bwa)

A full-featured bilingual (RU / EN) RSS news client and background `sysmodule` for modded Nintendo Switch consoles running Atmosphère.

### Features:
* **5 News Categories (RU & EN):** Politics, Games, Tech, Medicine, and Updates.
* **Article Reader with Images:** Loads article previews and thumbnails directly inside the app.
* **Background Monitoring (`NewSX Notify`):** Polls all enabled categories every 90 seconds on the Home Menu and in-game.
* **Synchronized Feedback:** Triggers audio chime, `HOME` button LED (in wireless and docked modes), and **HD Rumble** simultaneously (6 vibration modes: Quick Click 60ms, Double Pulse, Long Wave 1.2s, Triple Knock, Soft Pulse, and No Rumble).
* **Shared Configuration:** Settings are saved to `sdmc:/config/NewSX/config.ini` and automatically applied in the background.

### Installation:
1. Download **`NewSX-Pack.zip`** from the [Releases](../../releases) page and extract it.
2. Copy the **`atmosphere`** and **`switch`** folders to the root of your Nintendo Switch SD card (merge/overwrite if asked).
3. Reboot your Switch (the background module starts automatically via `boot2.flag`) or toggle **`NewSX Notify`** manually in **Ultrahand -> Sysmodules**.
4. Launch **NewSX** from the Homebrew Menu (`R` + launch any title or via Album).
