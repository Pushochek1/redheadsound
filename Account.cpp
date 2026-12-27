// ===========================================================================
//  RedHeadSound — локальный консольный онлайн-кинотеатр (C++17, MSVC 2022)
//  Файл: Account.cpp — МОДУЛЬ 1 «Личный кабинет»
//
//  Экран входа и экран регистрации (две вкладки, как на диаграмме состояний):
//    * «ВХОД»         — логин + пароль (символы скрыты звёздочками);
//    * «РЕГИСТРАЦИЯ»  — логин, отображаемое имя, пароль и его повтор.
//  Работа с аккаунтами исключений не бросает: Storage возвращает bool +
//  текст ошибки, поэтому общее число блоков try/catch в проекте остаётся три.
//
//  Здесь находится СВЯЗКА №1 задания преподавателя:
//    try   -> функция saveUserProfileSafely() в этом файле (Account.cpp);
//    throw -> Storage::saveUserProfile() в файле Core.cpp;
//    catch -> файл AccountCatch.inc, подключённый через #include внутри функции.
// ===========================================================================

#include "Core.h"

#include <cctype>
#include <sstream>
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
constexpr int kMenuItemRegister = 2;
constexpr int kMenuItemRename = 3;
constexpr int kMenuItemWatchHistory = 4;
constexpr int kMenuItemSaveProfile = 5;
constexpr int kMenuItemLogout = 6;
constexpr int kMenuItemErrorTest = 9;
constexpr int kInvalidMenuChoice = -1;
constexpr int kLoginTabIndex = 0;
constexpr int kRegisterTabIndex = 1;
constexpr int kNoActiveTabIndex = -1;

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

bool isValidPassword(const std::string& password) {
    return password.size() >= kMinimumPasswordLength;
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

// ---------------------------------------------------------------------------
//  Оформление: правила логина и переключатель вкладок «Вход / Регистрация»
// ---------------------------------------------------------------------------
void printLoginRules() {
    printMessageInfo("логин: латиница, цифры и символы _ - . ; длина от 3 до 24 символов");
    printMessageInfo("пароль: не короче 6 символов, на экране заменяется звёздочками");
}

void printTabStrip(int activeTabIndex) {
    std::ostringstream tabLine;
    const std::string loginTab = "  ВХОД  ";
    const std::string registerTab = "  РЕГИСТРАЦИЯ  ";

    if (activeTabIndex == kLoginTabIndex) {
        tabLine << RHS_COLOR_PANEL_BG << RHS_COLOR_BRIGHT_RED << RHS_COLOR_BOLD << loginTab << RHS_COLOR_RESET;
    } else {
        tabLine << RHS_COLOR_GRAY << loginTab << RHS_COLOR_RESET;
    }
    tabLine << "  ";
    if (activeTabIndex == kRegisterTabIndex) {
        tabLine << RHS_COLOR_PANEL_BG << RHS_COLOR_BRIGHT_RED << RHS_COLOR_BOLD << registerTab << RHS_COLOR_RESET;
    } else {
        tabLine << RHS_COLOR_GRAY << registerTab << RHS_COLOR_RESET;
    }
    printBoxTop();
    printBoxLine(tabLine.str());
    printBoxBottom();
}

// ---------------------------------------------------------------------------
//  Вкладка «ВХОД»
// ---------------------------------------------------------------------------
bool performLoginScreen() {
    printAppHeader();
    printScreenTitle("ВХОД В АККАУНТ", "вкладка 1 из 2");
    printTabStrip(kLoginTabIndex);
    printLoginRules();

    const std::string enteredLogin = readLine("\n  Логин: ");
    if (isInputClosed() || enteredLogin.empty()) {
        return false;   // Enter на пустом поле — отмена
    }
    const std::string enteredPassword = readPassword("  Пароль: ");
    if (isInputClosed()) {
        return false;
    }

    std::string errorMessage;
    const std::string passwordHash = hashPassword(enteredLogin, enteredPassword);
    if (!Storage::instance().authenticateAccount(enteredLogin, passwordHash, errorMessage)) {
        std::cout << std::endl;
        printMessageError("Неверный логин или пароль.");
        printMessageInfo("Проверьте раскладку клавиатуры и Caps Lock.");
        printMessageInfo("Аккаунта ещё нет? Выберите «2 — Регистрация».");
        waitForEnter();
        return false;
    }

    const User userProfile = Storage::instance().getUserProfile();
    std::cout << std::endl;
    printMessageSuccess("Вход выполнен: " + userProfile.displayName + " (@" + userProfile.login + ")");
    if (!errorMessage.empty()) {
        // Профиль из версии 1 файла: пароль только что задан для него.
        printMessageInfo(errorMessage);
    }
    waitForEnter();
    return true;
}

// ---------------------------------------------------------------------------
//  Вкладка «РЕГИСТРАЦИЯ»
// ---------------------------------------------------------------------------
bool performRegistrationScreen() {
    printAppHeader();
    printScreenTitle("РЕГИСТРАЦИЯ", "вкладка 2 из 2");
    printTabStrip(kRegisterTabIndex);
    printLoginRules();

    const std::string enteredLogin = readLine("\n  Придумайте логин: ");
    if (isInputClosed() || enteredLogin.empty()) {
        return false;
    }
    if (!isValidLogin(enteredLogin)) {
        std::cout << std::endl;
        printMessageError("Логин не подходит под правила.");
        printMessageInfo("Нужны латиница, цифры и символы _ - . ; длина от 3 до 24 символов.");
        waitForEnter();
        return false;
    }
    if (Storage::instance().hasAccount(enteredLogin)) {
        std::cout << std::endl;
        printMessageError("Такой аккаунт уже существует.");
        printMessageInfo("Войдите на вкладке «ВХОД» или придумайте другой логин.");
        waitForEnter();
        return false;
    }

    std::string enteredDisplayName = readLine("  Отображаемое имя (Enter — как логин): ");
    if (isInputClosed()) {
        return false;
    }
    if (enteredDisplayName.size() > kMaximumDisplayNameLength) {
        printMessageWarning("Имя слишком длинное — будет использован логин.");
        enteredDisplayName.clear();
    }

    const std::string firstPassword = readPassword("  Пароль (не короче 6 символов): ");
    if (isInputClosed()) {
        return false;
    }
    if (!isValidPassword(firstPassword)) {
        std::cout << std::endl;
        printMessageError("Пароль слишком короткий: минимум 6 символов.");
        waitForEnter();
        return false;
    }
    const std::string repeatedPassword = readPassword("  Повторите пароль: ");
    if (isInputClosed()) {
        return false;
    }
    if (firstPassword != repeatedPassword) {
        std::cout << std::endl;
        printMessageError("Пароли не совпадают.");
        waitForEnter();
        return false;
    }

    std::string errorMessage;
    const std::string passwordHash = hashPassword(enteredLogin, firstPassword);
    if (!Storage::instance().registerAccount(enteredLogin, enteredDisplayName, passwordHash, errorMessage)) {
        std::cout << std::endl;
        if (errorMessage == "такой аккаунт уже существует") {
            printMessageError("Такой аккаунт уже существует.");
        } else {
            printMessageError("Не удалось создать аккаунт: " + errorMessage);
        }
        waitForEnter();
        return false;
    }

    const User userProfile = Storage::instance().getUserProfile();
    std::cout << std::endl;
    printMessageSuccess("Аккаунт «" + userProfile.login + "» создан, вы вошли в личный кабинет.");
    printMessageInfo("Профиль сохранён в " + std::string(kUserDataFileName) + ".");
    waitForEnter();
    return true;
}

// ---------------------------------------------------------------------------
//  Экран «Вход и регистрация»: две вкладки как на диаграмме состояний
// ---------------------------------------------------------------------------
bool runAuthenticationScreen() {
    while (true) {
        printAppHeader();
        printScreenTitle("ВХОД И РЕГИСТРАЦИЯ", "гостевой режим");
        printTabStrip(kNoActiveTabIndex);

        printBoxTop("Аккаунт нужен, чтобы хранить подписку и прогресс просмотра");
        printBoxMenuItem(kMenuItemLogin, "Вход", "у меня уже есть аккаунт");
        printBoxMenuItem(kMenuItemRegister, "Регистрация", "создать новый аккаунт");
        printBoxMenuItem(kMenuItemBackToMainMenu, "Назад", "продолжить как гость");
        printBoxBottom();
        printMessageInfo("Гость может смотреть каталог, но прогресс просмотра сохраняется отдельно.");

        std::cout << "\n  Ваш выбор: ";
        const int menuChoice = readInt(kMenuItemBackToMainMenu, kMenuItemRegister, kInvalidMenuChoice);
        if (isInputClosed()) {
            return false;
        }

        switch (menuChoice) {
            case kMenuItemLogin:
                if (performLoginScreen()) {
                    return true;
                }
                break;
            case kMenuItemRegister:
                if (performRegistrationScreen()) {
                    return true;
                }
                break;
            case kMenuItemBackToMainMenu:
                return false;
            default:
                std::cout << std::endl;
                printMessageError("Нет такого пункта меню.");
                waitForEnter();
                break;
        }
    }
}

// ---------------------------------------------------------------------------
//  Изменение отображаемого имени
// ---------------------------------------------------------------------------
void runRenameFlow() {
    User workingUser = Storage::instance().getUserProfile();
    if (!workingUser.isLoggedIn) {
        printAppHeader();
        printMessageWarning("Сначала войдите в аккаунт.");
        waitForEnter();
        return;
    }

    printAppHeader();
    printScreenTitle("ИМЯ В КАБИНЕТЕ", "видно в шапке приложения");
    printMessageInfo("Текущее имя: " + workingUser.displayName);

    const std::string enteredDisplayName = readLine("\n  Новое имя (Enter — отмена): ");
    if (isInputClosed() || enteredDisplayName.empty()) {
        return;
    }
    if (enteredDisplayName.size() > kMaximumDisplayNameLength) {
        printMessageError("Слишком длинное имя (максимум 40 символов).");
        waitForEnter();
        return;
    }

    workingUser.displayName = enteredDisplayName;
    if (saveUserProfileSafely(workingUser)) {
        printMessageSuccess("Имя обновлено: " + workingUser.displayName);
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  История просмотров текущего аккаунта
// ---------------------------------------------------------------------------
void runWatchHistoryScreen() {
    printAppHeader();
    printScreenTitle("ИСТОРИЯ ПРОСМОТРОВ", "только этот аккаунт");

    const std::vector<WatchProgress> watchHistory = Storage::instance().getWatchHistory();
    if (watchHistory.empty()) {
        printMessageWarning("Пока ничего не смотрели. Откройте каталог (пункт 2 главного меню).");
        waitForEnter();
        return;
    }

    std::size_t listPosition = 0;
    for (const WatchProgress& progress : watchHistory) {
        const std::optional<Movie> foundMovie = Storage::instance().findMovie(progress.movieId);
        if (!foundMovie.has_value()) {
            continue;
        }
        ++listPosition;
        std::cout << std::endl << "  " << RHS_COLOR_GRAY << listPosition << ". " << RHS_COLOR_RESET
                  << RHS_COLOR_BRIGHT_RED << movieKindLabel(foundMovie.value()) << RHS_COLOR_RESET
                  << ' ' << RHS_COLOR_WHITE << foundMovie->title << RHS_COLOR_RESET
                  << RHS_COLOR_GRAY << " (" << foundMovie->releaseYear << ")" << RHS_COLOR_RESET << std::endl;
        printProgressBar(progress.lastPositionSec, foundMovie->durationSec);
        printScreenFooter("последнее обновление: " + progress.updatedAt);
    }

    printSeparator('-');
    printMessageInfo("всего по времени просмотра: " + formatDuration(Storage::instance().getTotalWatchedSeconds()));
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Пункт 9 — демонстрация задания преподавателя.
//  Специально передаём профиль без логина: Core.cpp выбрасывает
//  std::invalid_argument, catch в AccountCatch.inc его печатает.
// ---------------------------------------------------------------------------
void runAccountErrorTest() {
    printAppHeader();
    printScreenTitle("ТЕСТ ОШИБКИ №1", "Account.cpp -> Core.cpp -> AccountCatch.inc");

    printMessageInfo("Сейчас будет вызвано сохранение профиля БЕЗ логина.");
    printMessageInfo("Core.cpp бросит std::invalid_argument, его поймает AccountCatch.inc.");
    printSeparator('-');

    User brokenProfile = Storage::instance().getUserProfile();
    brokenProfile.login.clear();   // намеренная порча данных

    const bool isProfileSaved = saveUserProfileSafely(brokenProfile);
    if (!isProfileSaved) {
        std::cout << std::endl;
        printMessageSuccess("Именно так и должно быть: исключение поймано, приложение работает дальше.");
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Выход из аккаунта
// ---------------------------------------------------------------------------
void runLogoutFlow() {
    Storage::instance().logoutAccount();
    printMessageSuccess("Вы вышли из аккаунта.");
    printMessageInfo("Прогресс просмотра сохранён и вернётся при следующем входе.");
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Личный кабинет вошедшего пользователя
//  true  — состояние изменилось (выход из аккаунта), экран нужно перерисовать;
//  false — возврат в главное меню.
// ---------------------------------------------------------------------------
bool runAccountHubScreen() {
    while (true) {
        const User userProfile = Storage::instance().getUserProfile();
        const int watchedCount = static_cast<int>(Storage::instance().getWatchHistory().size());

        printAppHeader();
        printBoxTop();
        printBoxLine(std::string(RHS_COLOR_BRIGHT_RED) + RHS_COLOR_BOLD + "ЛИЧНЫЙ КАБИНЕТ" + RHS_COLOR_RESET);
        printBoxSeparator();
        printBoxLine(std::string(RHS_COLOR_GRAY) + "логин:     " + RHS_COLOR_RESET
                     + RHS_COLOR_WHITE + userProfile.login + RHS_COLOR_RESET);
        printBoxLine(std::string(RHS_COLOR_GRAY) + "имя:       " + RHS_COLOR_RESET
                     + RHS_COLOR_BRIGHT_RED + userProfile.displayName + RHS_COLOR_RESET);
        printBoxLine(std::string(RHS_COLOR_GRAY) + "подписка:  " + RHS_COLOR_RESET
                     + planToRussianText(userProfile.plan) + RHS_COLOR_GRAY
                     + (userProfile.subscriptionValidUntil.empty()
                            ? std::string()
                            : "  до " + userProfile.subscriptionValidUntil)
                     + RHS_COLOR_RESET);
        printBoxLine(std::string(RHS_COLOR_GRAY) + "в истории: " + RHS_COLOR_RESET
                     + RHS_COLOR_WHITE + std::to_string(watchedCount) + RHS_COLOR_RESET
                     + RHS_COLOR_GRAY + "  ·  всего просмотрено "
                     + formatDuration(Storage::instance().getTotalWatchedSeconds()) + RHS_COLOR_RESET);
        printBoxBottom();

        printBoxTop("Действия");
        printBoxMenuItem(kMenuItemRename, "Изменить отображаемое имя", "");
        printBoxMenuItem(kMenuItemWatchHistory, "Моя история просмотров", "");
        printBoxMenuItem(kMenuItemSaveProfile, "Сохранить профиль", std::string(kUserDataFileName));
        printBoxMenuItem(kMenuItemLogout, "Выйти из аккаунта", "");
        printBoxMenuItem(kMenuItemErrorTest, "Тест ошибки", "сохранение без логина");
        printBoxMenuItem(kMenuItemBackToMainMenu, "Назад", "в главное меню");
        printBoxBottom();

        std::cout << "\n  Ваш выбор: ";
        const int menuChoice = readInt(kMenuItemBackToMainMenu, kMenuItemErrorTest, kInvalidMenuChoice);
        if (isInputClosed()) {
            return false;
        }

        switch (menuChoice) {
            case kMenuItemRename:
                runRenameFlow();
                break;
            case kMenuItemWatchHistory:
                runWatchHistoryScreen();
                break;
            case kMenuItemSaveProfile: {
                const User currentProfile = Storage::instance().getUserProfile();
                if (saveUserProfileSafely(currentProfile)) {
                    printMessageSuccess("Профиль записан в " + std::string(kUserDataFileName) + ".");
                }
                waitForEnter();
                break;
            }
            case kMenuItemLogout:
                runLogoutFlow();
                return true;
            case kMenuItemErrorTest:
                runAccountErrorTest();
                break;
            case kMenuItemBackToMainMenu:
                return false;
            default:
                std::cout << std::endl;
                printMessageError("Нет такого пункта меню.");
                waitForEnter();
                break;
        }
    }
}

} // anonymous namespace

// ===========================================================================
//  Точка входа модуля «Личный кабинет»
// ===========================================================================
void runAccountModule() {
    while (true) {
        if (!Storage::instance().getUserProfile().isLoggedIn) {
            if (!runAuthenticationScreen()) {
                return;   // гость ушёл в главное меню
            }
        }
        if (!runAccountHubScreen()) {
            return;       // возврат в главное меню
        }
        // Сюда попадаем после выхода из аккаунта: показываем вкладки входа снова.
    }
}

} // namespace redhead
