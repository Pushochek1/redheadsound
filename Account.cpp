// ===========================================================================
//  RedHeadSound — локальный консольный онлайн-кинотеатр (C++17, MSVC 2022)
//  Файл: Account.cpp — МОДУЛЬ 1 «Личный кабинет»
//
//  Здесь находится СВЯЗКА №1 задания преподавателя:
//    try   -> функция saveUserProfileSafely() в этом файле (Account.cpp);
//    throw -> Storage::saveUserProfile() в файле Core.cpp;
//    catch -> файл AccountCatch.inc, подключённый через #include внутри функции.
// ===========================================================================

#include "Core.h"

#include <cctype>
#include <string>
#include <vector>

namespace redhead {
namespace {

// ---------------------------------------------------------------------------
//  Именованные константы модуля
// ---------------------------------------------------------------------------
constexpr std::size_t kMinimumLoginLength = 3;
constexpr std::size_t kMaximumLoginLength = 24;
constexpr std::size_t kMaximumDisplayNameLength = 40;
constexpr int kMenuItemBackToMainMenu = 0;
constexpr int kMenuItemLogin = 1;
constexpr int kMenuItemRename = 2;
constexpr int kMenuItemWatchHistory = 3;
constexpr int kMenuItemSaveProfile = 4;
constexpr int kMenuItemErrorTest = 9;
constexpr int kInvalidMenuChoice = -1;

// ---------------------------------------------------------------------------
//  Проверка логина: только латиница, цифры и символы _ - .
// ---------------------------------------------------------------------------
bool isLoginCharacterAllowed(char symbol) {
    const unsigned char rawSymbol = static_cast<unsigned char>(symbol);
    if (std::isalnum(rawSymbol) != 0) {
        return rawSymbol < 0x80;   // кириллица в логине не допускается
    }
    return symbol == '_' || symbol == '-' || symbol == '.';
}

bool isValidLogin(const std::string& login) {
    if (login.size() < kMinimumLoginLength || login.size() > kMaximumLoginLength) {
        return false;
    }
    for (const char symbol : login) {
        if (!isLoginCharacterAllowed(symbol)) {
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
//  СВЯЗКА №1: сохранение профиля пользователя.
//  try — в этом файле, catch — в AccountCatch.inc (подключается ниже).
// ---------------------------------------------------------------------------
bool saveUserProfileSafely(const User& userProfile) {
    // ======================= НАЧАЛО БЛОКА TRY №1 ==========================
    try {
        // throw рождается внутри Core.cpp (Storage::saveUserProfile -> writeUserDataFileLocked)
        Storage::instance().saveUserProfile(userProfile);
        return true;
    }
#include "AccountCatch.inc"   // <-- БЛОК CATCH №1 живёт в отдельном файле
    // ======================== КОНЕЦ БЛОКА TRY №1 ==========================
}

void printLoginRules() {
    std::cout << RHS_COLOR_GRAY
              << "  Логин: латиница, цифры, символы _ - . ; длина от "
              << kMinimumLoginLength << " до " << kMaximumLoginLength << " символов."
              << RHS_COLOR_RESET << std::endl;
}

// ---------------------------------------------------------------------------
//  Вход в личный кабинет
// ---------------------------------------------------------------------------
void runLoginFlow() {
    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "Вход в личный кабинет"
              << RHS_COLOR_RESET << std::endl;
    printLoginRules();

    const std::string enteredLogin = readLine("\n  Введите логин (Enter — отмена): ");
    if (isInputClosed() || enteredLogin.empty()) {
        return;
    }
    if (!isValidLogin(enteredLogin)) {
        std::cout << RHS_COLOR_RED << "  Логин не подходит под правила." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    // Если пользователь входит под тем же логином — подхватываем сохранённый
    // профиль (тариф и дату окончания подписки), иначе создаём новый.
    const User storedUser = Storage::instance().getUserProfile();
    User workingUser;
    if (storedUser.isLoggedIn && storedUser.login == enteredLogin) {
        workingUser = storedUser;
        std::cout << RHS_COLOR_GREEN << "  Профиль «" << enteredLogin << "» найден в "
                  << kUserDataFileName << RHS_COLOR_RESET << std::endl;
    } else {
        workingUser.login = enteredLogin;
        workingUser.displayName = enteredLogin;
        std::cout << RHS_COLOR_GRAY << "  Создаётся новый профиль «" << enteredLogin << "»."
                  << RHS_COLOR_RESET << std::endl;
    }

    const std::string enteredDisplayName = readLine("  Отображаемое имя (можно по-русски, Enter — оставить «"
                                                    + workingUser.displayName + "»): ");
    if (!enteredDisplayName.empty()) {
        if (enteredDisplayName.size() > kMaximumDisplayNameLength) {
            std::cout << RHS_COLOR_YELLOW << "  Имя слишком длинное, оставлено прежнее значение."
                      << RHS_COLOR_RESET << std::endl;
        } else {
            workingUser.displayName = enteredDisplayName;
        }
    }

    workingUser.isLoggedIn = true;
    if (saveUserProfileSafely(workingUser)) {
        std::cout << RHS_COLOR_GREEN << "\n  Готово: вы вошли как " << workingUser.displayName
                  << " (" << workingUser.login << ")." << RHS_COLOR_RESET << std::endl;
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Изменение отображаемого имени
// ---------------------------------------------------------------------------
void runRenameFlow() {
    User workingUser = Storage::instance().getUserProfile();
    if (!workingUser.isLoggedIn) {
        printAppHeader();
        std::cout << "  " << RHS_COLOR_YELLOW << "Сначала войдите в личный кабинет (пункт 1)."
                  << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    printAppHeader();
    std::cout << "  Текущее имя: " << RHS_COLOR_BRIGHT_RED << workingUser.displayName
              << RHS_COLOR_RESET << std::endl;
    const std::string enteredDisplayName = readLine("  Новое имя (Enter — отмена): ");
    if (isInputClosed() || enteredDisplayName.empty()) {
        return;
    }
    if (enteredDisplayName.size() > kMaximumDisplayNameLength) {
        std::cout << RHS_COLOR_RED << "  Слишком длинное имя (максимум "
                  << kMaximumDisplayNameLength << " символов)." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    workingUser.displayName = enteredDisplayName;
    if (saveUserProfileSafely(workingUser)) {
        std::cout << RHS_COLOR_GREEN << "  Имя обновлено: " << workingUser.displayName
                  << RHS_COLOR_RESET << std::endl;
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  История просмотров
// ---------------------------------------------------------------------------
void runWatchHistoryScreen() {
    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "История просмотров"
              << RHS_COLOR_RESET << std::endl;
    printSeparator('-');

    const std::vector<WatchProgress> watchHistory = Storage::instance().getWatchHistory();
    if (watchHistory.empty()) {
        std::cout << "  " << RHS_COLOR_GRAY << "Пока ничего не смотрели. Откройте каталог."
                  << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    for (const WatchProgress& progress : watchHistory) {
        const std::optional<Movie> foundMovie = Storage::instance().findMovie(progress.movieId);
        if (!foundMovie.has_value()) {
            continue;
        }
        std::cout << "  " << RHS_COLOR_BRIGHT_RED << movieKindLabel(foundMovie.value()) << RHS_COLOR_RESET
                  << ' ' << RHS_COLOR_WHITE << foundMovie->title << RHS_COLOR_RESET
                  << RHS_COLOR_GRAY << " (" << foundMovie->releaseYear << ")" << RHS_COLOR_RESET << std::endl;
        printProgressBar(progress.lastPositionSec, foundMovie->durationSec);
        std::cout << "  " << RHS_COLOR_GRAY << "последнее обновление: " << progress.updatedAt
                  << RHS_COLOR_RESET << std::endl;
    }

    printSeparator('-');
    std::cout << "  " << RHS_COLOR_GRAY << "Всего по времени просмотра: " << RHS_COLOR_WHITE
              << formatDuration(Storage::instance().getTotalWatchedSeconds())
              << RHS_COLOR_RESET << std::endl;
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Пункт 9 — демонстрация задания преподавателя.
//  Специально передаём профиль без логина: Core.cpp выбрасывает
//  std::invalid_argument, catch в AccountCatch.inc его печатает.
// ---------------------------------------------------------------------------
void runAccountErrorTest() {
    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "Тест ошибки №1 (связка Account.cpp / Core.cpp)"
              << RHS_COLOR_RESET << std::endl;
    printSeparator('-');
    std::cout << "  Сейчас будет вызвано сохранение профиля БЕЗ логина." << std::endl;
    std::cout << "  Core.cpp бросит std::invalid_argument, его поймает AccountCatch.inc." << std::endl;
    printSeparator('-');

    User brokenProfile = Storage::instance().getUserProfile();
    brokenProfile.login.clear();   // намеренная порча данных

    const bool isProfileSaved = saveUserProfileSafely(brokenProfile);
    if (!isProfileSaved) {
        std::cout << RHS_COLOR_GREEN << "\n  Именно так и должно быть: исключение поймано, "
                  << "приложение продолжает работу." << RHS_COLOR_RESET << std::endl;
    }
    waitForEnter();
}

} // anonymous namespace

// ===========================================================================
//  Точка входа модуля «Личный кабинет»
// ===========================================================================
void runAccountModule() {
    while (true) {
        printAppHeader();
        std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "ЛИЧНЫЙ КАБИНЕТ"
                  << RHS_COLOR_RESET << std::endl;
        printUserStatusLine(Storage::instance().getUserProfile());
        printSeparator('-');
        std::cout << "   " << kMenuItemLogin << " — Войти или сменить пользователя" << std::endl;
        std::cout << "   " << kMenuItemRename << " — Изменить отображаемое имя" << std::endl;
        std::cout << "   " << kMenuItemWatchHistory << " — Моя история просмотров" << std::endl;
        std::cout << "   " << kMenuItemSaveProfile << " — Сохранить профиль в " << kUserDataFileName << std::endl;
        std::cout << "   " << kMenuItemErrorTest << " — Тест ошибки (сохранение профиля без логина)" << std::endl;
        std::cout << "   " << kMenuItemBackToMainMenu << " — Назад в главное меню" << std::endl;
        std::cout << "\n  Ваш выбор: ";

        const int menuChoice = readInt(kMenuItemBackToMainMenu, kMenuItemErrorTest, kInvalidMenuChoice);
        if (isInputClosed()) {
            return;
        }

        switch (menuChoice) {
            case kMenuItemLogin:
                runLoginFlow();
                break;
            case kMenuItemRename:
                runRenameFlow();
                break;
            case kMenuItemWatchHistory:
                runWatchHistoryScreen();
                break;
            case kMenuItemSaveProfile: {
                const User currentProfile = Storage::instance().getUserProfile();
                if (!currentProfile.isLoggedIn) {
                    printAppHeader();
                    std::cout << "  " << RHS_COLOR_YELLOW << "Сначала войдите в личный кабинет (пункт 1)."
                              << RHS_COLOR_RESET << std::endl;
                    waitForEnter();
                    break;
                }
                if (saveUserProfileSafely(currentProfile)) {
                    std::cout << "  " << RHS_COLOR_GREEN << "Профиль записан в " << kUserDataFileName
                              << RHS_COLOR_RESET << std::endl;
                }
                waitForEnter();
                break;
            }
            case kMenuItemErrorTest:
                runAccountErrorTest();
                break;
            case kMenuItemBackToMainMenu:
                return;
            default:
                std::cout << "  " << RHS_COLOR_RED << "Нет такого пункта меню." << RHS_COLOR_RESET << std::endl;
                waitForEnter();
                break;
        }
    }
}

} // namespace redhead
