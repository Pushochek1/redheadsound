// ===========================================================================
//  RedHeadSound — локальный консольный онлайн-кинотеатр (C++17, MSVC 2022)
//  Файл: main.cpp — точка входа приложения
//
//  Что происходит при запуске:
//    1) включаем ANSI-цвета (ENABLE_VIRTUAL_TERMINAL_PROCESSING) и UTF-8;
//    2) ставим обработчик консольных сигналов (CTRL_CLOSE_EVENT, CTRL_C_EVENT),
//       чтобы прогресс просмотра сохранялся даже при закрытии окна крестиком;
//    3) читаем userdata.tsv;
//    4) крутим главное меню (в нём же вход в панель администратора);
//    5) при штатном выходе сохраняем данные ещё раз (без std::atexit — он бы
//       сработал уже после разрушения синглтона Storage, это UB).
// ===========================================================================

#include "Core.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace redhead {
namespace {

// ---------------------------------------------------------------------------
//  Именованные константы модуля
// ---------------------------------------------------------------------------
constexpr int kMenuItemAccount = 1;
constexpr int kMenuItemCatalog = 2;
constexpr int kMenuItemPayment = 3;
constexpr int kMenuItemTop250 = 4;
constexpr int kMenuItemAdmin = 5;   // панель администратора (UseCase «Админ»)
constexpr int kMenuItemExit = 0;
constexpr int kInvalidChoice = -1;

#ifdef _WIN32
// ---------------------------------------------------------------------------
//  Обработчик консольных сигналов Windows.
//  Выполняется в ОТДЕЛЬНОМ потоке — именно поэтому Storage защищён мьютексом.
//  Возвращаем FALSE, чтобы после сохранения сработала стандартная обработка
//  (процесс завершится), но данные уже на диске.
// ---------------------------------------------------------------------------
BOOL WINAPI consoleControlHandler(DWORD controlType) {
    switch (controlType) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_LOGOFF_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            // noexcept-вариант: в обработчике сигналов исключения недопустимы.
            Storage::instance().flushToDiskNoThrow();
            return FALSE;
        default:
            return FALSE;
    }
}
#endif

void printMainMenu() {
    printAppHeader();

    printBoxTop("Главное меню");
    printBoxMenuItem(kMenuItemAccount, "Вход / Личный кабинет", "вход, регистрация, история");
    printBoxMenuItem(kMenuItemCatalog, "Каталог фильмов и сериалов", "поиск, фильтры, просмотр");
    printBoxMenuItem(kMenuItemPayment, "Оплата подписки", "тарифы и срок действия");
    printBoxMenuItem(kMenuItemTop250, "Подборка «Топ-250»", "лучшее по рейтингу");
    printBoxMenuItem(kMenuItemAdmin, "Панель администратора", "добавить / изменить / удалить");
    printBoxMenuItem(kMenuItemExit, "Сохранить и выйти", "");
    printBoxBottom();

    printMessageInfo("Пункт 1 открывает вход и регистрацию; прогресс просмотра хранится за аккаунтом.");
    std::cout << "\n  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "Ваш выбор: "
              << RHS_COLOR_RESET << std::flush;
}

void runMainMenu() {
    while (true) {
        printMainMenu();

        const int menuChoice = readInt(kMenuItemExit, kMenuItemAdmin, kInvalidChoice);
        if (isInputClosed()) {
            return;   // ввод закончился (Ctrl+Z или конец файла) — корректно выходим
        }

        switch (menuChoice) {
            case kMenuItemAccount:
                runAccountModule();
                break;
            case kMenuItemCatalog:
                runCatalogModule();
                break;
            case kMenuItemPayment:
                runPaymentModule();
                break;
            case kMenuItemTop250:
                runTop250Module();
                break;
            case kMenuItemAdmin:
                runAdminModule();
                break;
            case kMenuItemExit:
                return;
            default:
                std::cout << "  " << RHS_COLOR_RED << "Нет такого пункта меню." << RHS_COLOR_RESET << std::endl;
                waitForEnter();
                break;
        }
    }
}

} // anonymous namespace
} // namespace redhead

int main() {
    using namespace redhead;

    // 1. Красно-чёрная тема и UTF-8 в консоли Windows.
    enableVirtualTerminal();

    // 2. Сохранение прогресса при закрытии окна / Ctrl+C.
#ifdef _WIN32
    SetConsoleCtrlHandler(consoleControlHandler, TRUE);
#endif

    // 3. Чтение локального файла userdata.tsv (если его нет — чистый старт).
    Storage::instance().loadFromDisk();

    // 4. Главное меню.
    runMainMenu();

    // 5. Штатный выход: явное сохранение (никакого std::atexit).
    Storage::instance().flushToDiskNoThrow();

    std::cout << std::endl;
    printMessageSuccess(std::string("Данные сохранены в ") + kUserDataFileName + ".");
    printMessageInfo(std::string("Спасибо, что выбрали ") + kApplicationName + "!");
    return 0;
}
