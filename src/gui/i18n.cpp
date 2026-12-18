#include "i18n.hpp"

namespace dux::gui {

namespace {
Lang g_lang = Lang::En;
}

void set_lang(Lang l) { g_lang = l; }
Lang lang() { return g_lang; }

const char* tr(S s) {
    const bool ru = g_lang == Lang::Ru;
#define L(en, rus) return ru ? rus : en
    switch (s) {
        case S::Tagline: L("See where your disk space went.", "Узнайте, куда ушло место на диске.");
        case S::PathHint: L("Folder path...", "Путь к папке...");
        case S::Browse: L("Browse", "Обзор");
        case S::Scan: L("Scan", "Сканировать");
        case S::QuickStart: L("Quick start", "Быстрый старт");
        case S::Volumes: L("Drives", "Диски");
        case S::Recent: L("Recent", "Недавние");
        case S::Clear: L("Clear", "Очистить");
        case S::DropHint: L("Tip: drop any folder onto this window to scan it",
                            "Совет: перетащите папку в окно, чтобы просканировать её");
        case S::FreeOf: L("%s free of %s", "%s своб. из %s");
        case S::Home: L("Home", "Домашняя");
        case S::Desktop: L("Desktop", "Рабочий стол");
        case S::Documents: L("Documents", "Документы");
        case S::Downloads: L("Downloads", "Загрузки");
        case S::Pictures: L("Pictures", "Изображения");
        case S::Music: L("Music", "Музыка");
        case S::Videos: L("Videos", "Видео");
        case S::Scanning: L("Scanning", "Сканирование");
        case S::Files: L("Files", "Файлы");
        case S::Folders: L("Folders", "Папки");
        case S::Size: L("Size", "Размер");
        case S::Speed: L("Speed", "Скорость");
        case S::PerSec: L("%s / s", "%s / с");
        case S::Cancel: L("Cancel", "Отмена");
        case S::Elapsed: L("Elapsed", "Прошло");
        case S::TabContents: L("Contents", "Содержимое");
        case S::TabLargest: L("Largest files", "Крупные файлы");
        case S::TabTypes: L("File types", "Типы файлов");
        case S::ColName: L("Name", "Имя");
        case S::ColSize: L("Size", "Размер");
        case S::ColShare: L("Share", "Доля");
        case S::ColFiles: L("Files", "Файлов");
        case S::ColLocation: L("Location", "Где");
        case S::ColType: L("Type", "Тип");
        case S::ColCount: L("Count", "Кол-во");
        case S::UpOneLevel: L("Up one level", "На уровень выше");
        case S::SmallerFiles: L("%s smaller files", "ещё мелких файлов: %s");
        case S::NoExt: L("(no extension)", "(без расширения)");
        case S::Items: L("%s items", "объектов: %s");
        case S::ColorBy: L("Color", "Цвет");
        case S::ColorFolders: L("Folders", "Папки");
        case S::ColorTypes: L("Types", "Типы");
        case S::Depth: L("Depth", "Глубина");
        case S::TipUp: L("Up one level  (Backspace)", "На уровень выше  (Backspace)");
        case S::TipRescan: L("Rescan  (F5)", "Пересканировать  (F5)");
        case S::TipNewScan: L("New scan  (Ctrl+O)", "Новое сканирование  (Ctrl+O)");
        case S::TipSettings: L("Settings", "Настройки");
        case S::MenuOpen: L("Open", "Открыть");
        case S::MenuReveal: L("Show in file manager", "Показать в файловом менеджере");
        case S::MenuCopy: L("Copy path", "Копировать путь");
        case S::MenuScanHere: L("Scan only this folder", "Сканировать только эту папку");
        case S::StatusFiles: L("files", "файлов");
        case S::StatusFolders: L("folders", "папок");
        case S::StatusIn: L("in", "за");
        case S::Unreadable: L("%s unreadable", "нет доступа: %s");
        case S::Disk: L("Disk", "Диск");
        case S::Theme: L("Theme", "Тема");
        case S::Language: L("Language", "Язык");
        case S::SizeMode: L("Count size as", "Считать размер");
        case S::SizeDisk: L("On disk", "На диске");
        case S::SizeApparent: L("File length", "Длина файлов");
        case S::About: L("About", "О программе");
        case S::AboutLine: L("Fast disk usage explorer", "Быстрый анализатор места на диске");
        case S::License: L("Free and open source, MIT License", "Свободное ПО, лицензия MIT");
        case S::BuiltWith: L("Built with C++17, Dear ImGui and GLFW", "Сделано на C++17, Dear ImGui и GLFW");
        case S::Close: L("Close", "Закрыть");
        case S::ToastCancelled: L("Scan cancelled", "Сканирование отменено");
        case S::ToastCopied: L("Path copied to clipboard", "Путь скопирован");
        case S::ToastNotFound: L("Folder not found: %s", "Папка не найдена: %s");
        case S::ToastFailed: L("Scan failed: %s", "Ошибка сканирования: %s");
        case S::PickerTitle: L("Choose a folder", "Выберите папку");
        case S::Places: L("Places", "Места");
        case S::ScanThis: L("Scan this folder", "Сканировать эту папку");
        case S::NoSubfolders: L("No subfolders here", "Вложенных папок нет");
        case S::CannotOpen: L("Cannot open this folder", "Не удалось открыть папку");
        case S::Up: L("Up", "Вверх");
        case S::ThemeNebula: L("Nebula", "Туманность");
        case S::ThemeDaylight: L("Daylight", "День");
        case S::ThemePhosphor: L("Phosphor", "Фосфор");
        case S::CatImage: L("Images", "Изображения");
        case S::CatVideo: L("Video", "Видео");
        case S::CatAudio: L("Audio", "Аудио");
        case S::CatArchive: L("Archives & disk images", "Архивы и образы");
        case S::CatDocument: L("Documents", "Документы");
        case S::CatCode: L("Code & dev", "Код и разработка");
        case S::CatBinary: L("Apps & libraries", "Программы и библиотеки");
        case S::CatOther: L("Other", "Прочее");
        case S::EmptyFolder: L("This folder is empty", "Папка пуста");
        case S::OfTotal: L("of total", "от общего");
        case S::HiddenSpace: L("Hidden & system space", "Скрытое и системное");
        case S::HiddenSpaceTip:
            L("Used on this disk but not visible as files: snapshots (APFS, Time Machine), purgeable space, "
              "file system metadata and folders Dux is not allowed to read.",
              "Занято на диске, но не видно как файлы: снимки (APFS, Time Machine), очищаемое пространство, "
              "служебные данные файловой системы и папки, которые Dux не может прочитать.");
        case S::FullDiskAccessHint:
            L("Give Dux Full Disk Access and rescan to see more of it.",
              "Дайте Dux «Полный доступ к диску» и пересканируйте, чтобы увидеть больше.");
        case S::OpenPrivacySettings: L("Open Full Disk Access settings", "Открыть «Полный доступ к диску»");
        case S::UnreadableTip:
            L("These folders could not be read: they are protected by the system or belong to another user.",
              "Эти папки не удалось прочитать: они защищены системой или принадлежат другому пользователю.");
        case S::UnreadableTipMac:
            L("Protected by macOS. Click to open Full Disk Access settings, add Dux there, then rescan.",
              "Защищено macOS. Нажмите, чтобы открыть «Полный доступ к диску», добавьте туда Dux и пересканируйте.");
    }
#undef L
    return "";
}

}  // namespace dux::gui
