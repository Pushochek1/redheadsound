// ===========================================================================
//  RedHeadSound — локальный консольный онлайн-кинотеатр (C++17, MSVC 2022)
//  Файл: Core.cpp
//
//  Здесь живёт всё "ядро":
//    * включение ANSI-цветов и UTF-8 в консоли Windows;
//    * потокобезопасное хранилище Storage с атомарной записью userdata.tsv;
//    * консольные утилиты: безопасный ввод числа, полоса прогресса, даты.
//
//  ВАЖНО ДЛЯ ЗАДАНИЯ ПРЕПОДАВАТЕЛЯ (где находятся THROW):
//    Storage::saveUserProfile   — throw std::invalid_argument / std::runtime_error
//    Storage::saveWatchProgress — throw std::invalid_argument / std::runtime_error
//    Storage::flushToDisk       — throw std::runtime_error
//  Ловят их три блока catch в файлах:
//    AccountCatch.inc (подключается в Account.cpp),
//    CatalogCatch.inc (подключается в Catalog.cpp),
//    PaymentCatch.inc (подключается в Payment.cpp).
// ===========================================================================

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX                    // иначе windows.h ломает std::min / std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>               // ShellExecuteA — открыть трейлер в браузере
#include <conio.h>                  // _kbhit / _getch — неблокирующее чтение клавиши
#pragma comment(lib, "shell32.lib")
#else
#include <sys/select.h>             // select — неблокирующая проверка stdin
#include <termios.h>
#include <unistd.h>
#endif

#include "Core.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <thread>

namespace redhead {
namespace {

// ---------------------------------------------------------------------------
//  Именованные константы ядра (никаких "магических чисел" в коде)
// ---------------------------------------------------------------------------
constexpr int kMinimumReasonableYear = 1900;
constexpr char kFieldSeparator = '\t';

// Признак "входной поток закончился" (Enter не нажат, а ввод закрыт).
// Нужен, чтобы меню не зацикливались при перенаправленном вводе.
bool gInputStreamClosed = false;

// ---------------------------------------------------------------------------
//  Мелкие строковые помощники
// ---------------------------------------------------------------------------
std::vector<std::string> splitByCharacter(const std::string& text, char separator) {
    std::vector<std::string> parts;
    std::string currentPart;
    for (const char symbol : text) {
        if (symbol == separator) {
            parts.push_back(currentPart);
            currentPart.clear();
        } else {
            currentPart.push_back(symbol);
        }
    }
    parts.push_back(currentPart);
    return parts;
}

// Поиск значения "ключ=значение" среди полей TSV-строки.
std::string findFieldValue(const std::vector<std::string>& fields, const std::string& key) {
    const std::string keyPrefix = key + "=";
    for (const std::string& field : fields) {
        if (field.rfind(keyPrefix, 0) == 0) {
            return field.substr(keyPrefix.size());
        }
    }
    return std::string();
}

// Tab и перевод строки в значении сломали бы формат TSV — заменяем на пробел.
std::string sanitizeFieldValue(const std::string& rawValue) {
    std::string safeValue = rawValue;
    for (char& symbol : safeValue) {
        if (symbol == '\t' || symbol == '\n' || symbol == '\r') {
            symbol = ' ';
        }
    }
    return safeValue;
}

// ---------------------------------------------------------------------------
//  Кроссплатформенная обёртка над localtime.
//  В MSVC нет POSIX-функции localtime_r (была бы ошибка C3861),
//  поэтому на Windows используется localtime_s.
// ---------------------------------------------------------------------------
bool fillLocalTime(std::time_t timeValue, std::tm& localTime) {
    std::tm emptyTime{};
    localTime = emptyTime;
#ifdef _WIN32
    return localtime_s(&localTime, &timeValue) == 0;   // MSVC: (tm*, time_t*)
#else
    return localtime_r(&timeValue, &localTime) != nullptr; // POSIX: (time_t*, tm*)
#endif
}

std::string formatTimeValue(std::time_t timeValue, const char* formatText) {
    std::tm localTime{};
    if (!fillLocalTime(timeValue, localTime)) {
        return std::string();
    }
    char buffer[64] = {};
    if (std::strftime(buffer, sizeof(buffer), formatText, &localTime) == 0) {
        return std::string();
    }
    return std::string(buffer);
}

// Превращает "ГГГГ-ММ-ДД" в std::time_t (полдень указанного дня).
bool dateTextToTime(const std::string& dateText, std::time_t& resultTime) {
    if (dateText.size() != 10 || dateText[4] != '-' || dateText[7] != '-') {
        return false;
    }
    const int yearValue = parseIntegerText(dateText.substr(0, 4), -1);
    const int monthValue = parseIntegerText(dateText.substr(5, 2), -1);
    const int dayValue = parseIntegerText(dateText.substr(8, 2), -1);
    if (yearValue < kMinimumReasonableYear || monthValue < 1 || monthValue > 12 || dayValue < 1 || dayValue > 31) {
        return false;
    }
    std::tm parsedTime{};
    parsedTime.tm_year = yearValue - 1900;
    parsedTime.tm_mon = monthValue - 1;
    parsedTime.tm_mday = dayValue;
    parsedTime.tm_hour = 12;   // полдень: переход на летнее время не сдвинет дату
    parsedTime.tm_min = 0;
    parsedTime.tm_sec = 0;
    parsedTime.tm_isdst = -1;
    const std::time_t convertedTime = std::mktime(&parsedTime);
    if (convertedTime == static_cast<std::time_t>(-1)) {
        return false;
    }
    resultTime = convertedTime;
    return true;
}

// Начало сегодняшнего дня (по местному времени, в полдень — см. комментарий выше).
bool todayNoonTime(std::time_t& resultTime) {
    std::time_t nowTime = std::time(nullptr);
    std::tm localTime{};
    if (!fillLocalTime(nowTime, localTime)) {
        return false;
    }
    localTime.tm_hour = 12;
    localTime.tm_min = 0;
    localTime.tm_sec = 0;
    localTime.tm_isdst = -1;
    const std::time_t convertedTime = std::mktime(&localTime);
    if (convertedTime == static_cast<std::time_t>(-1)) {
        return false;
    }
    resultTime = convertedTime;
    return true;
}

// Атомарная запись: сначала пишем *.tmp, потом переименовываем в целевой файл.
// Возвращает false и текст ошибки вместо исключения — так эту же функцию
// может использовать безопасный для обработчика сигналов вариант записи.
bool writeTextFileAtomically(const std::string& targetFilePath, const std::string& payload, std::string& errorMessage) {
    const std::string temporaryFilePath = targetFilePath + kUserDataTemporarySuffix;
    {
        std::ofstream outputFile(temporaryFilePath, std::ios::binary | std::ios::trunc);
        if (!outputFile.is_open()) {
            errorMessage = "не удалось открыть временный файл " + temporaryFilePath;
            return false;
        }
        outputFile << payload;
        outputFile.flush();
        if (!outputFile.good()) {
            errorMessage = "ошибка записи во временный файл " + temporaryFilePath;
            return false;
        }
    } // здесь файл закрывается

    std::error_code operationError;
    std::filesystem::rename(temporaryFilePath, targetFilePath, operationError);
    if (!operationError) {
        return true;
    }

    // На некоторых файловых системах Windows rename не перезаписывает файл:
    // удаляем старую версию и пробуем переименовать ещё раз.
    std::error_code removeError;
    std::filesystem::remove(targetFilePath, removeError);
    operationError.clear();
    std::filesystem::rename(temporaryFilePath, targetFilePath, operationError);
    if (operationError) {
        errorMessage = "не удалось заменить файл " + targetFilePath + " (rename: " + operationError.message() + ")";
        return false;
    }
    return true;
}

} // anonymous namespace

// ===========================================================================
//  Общие помощники ядра (публичные: нужны каталогу и панели администратора)
// ===========================================================================

// Учебный хеш пароля: FNV-1a по строке «логин:пароль».
// ВНИМАНИЕ: это НЕ криптостойкая функция — для курсовой работы достаточно,
// чтобы пароль не лежал в файле в открытом виде.
std::string hashPassword(const std::string& login, const std::string& password) {
    const std::string sourceText = login + ':' + password;
    unsigned long long hashValue = 1469598103934665603ULL;   // FNV-1a (64 бита)
    for (const char symbol : sourceText) {
        hashValue ^= static_cast<unsigned long long>(static_cast<unsigned char>(symbol));
        hashValue *= 1099511628211ULL;
    }

    std::ostringstream hashText;
    hashText << std::hex << std::setw(16) << std::setfill('0') << hashValue;
    return hashText.str();
}

// Разбор целого числа БЕЗ исключений (std::stoi бросает — нам это не нужно).
int parseIntegerText(const std::string& text, int fallbackValue) {
    if (text.empty()) {
        return fallbackValue;
    }
    errno = 0;
    char* endPointer = nullptr;
    const long parsedValue = std::strtol(text.c_str(), &endPointer, 10);
    if (endPointer == text.c_str() || endPointer == nullptr || *endPointer != '\0' || errno == ERANGE) {
        return fallbackValue;
    }
    if (parsedValue < INT_MIN || parsedValue > INT_MAX) {
        return fallbackValue;
    }
    return static_cast<int>(parsedValue);
}

// Разбор дробного числа БЕЗ исключений (рейтинг в панели администратора).
double parseDecimalText(const std::string& text, double fallbackValue) {
    if (text.empty()) {
        return fallbackValue;
    }
    errno = 0;
    char* endPointer = nullptr;
    const double parsedValue = std::strtod(text.c_str(), &endPointer);
    if (endPointer == text.c_str() || endPointer == nullptr || *endPointer != '\0' || errno == ERANGE) {
        return fallbackValue;
    }
    return parsedValue;
}

// Ссылка на трейлер фильма с указанным идентификатором.
std::string makeTrailerUrl(int movieId) {
    std::ostringstream url;
    url << "https://www.youtube.com/watch?v=rhs-trailer-" << std::setw(3) << std::setfill('0') << movieId;
    return url.str();
}

// Ссылка на поток: /movies/7/master.m3u8 или /series/12/master.m3u8
std::string makeStreamUrl(bool isSeries, int movieId) {
    std::ostringstream url;
    url << "https://stream.redheadsound.example/" << (isSeries ? "series/" : "movies/")
        << movieId << "/master.m3u8";
    return url.str();
}

// ===========================================================================
//  Подписка: текст, длительность, цена
// ===========================================================================
std::string planToText(SubscriptionPlan plan) {
    switch (plan) {
        case SubscriptionPlan::Month:   return "Month";
        case SubscriptionPlan::Quarter: return "Quarter";
        case SubscriptionPlan::Year:    return "Year";
        case SubscriptionPlan::None:
        default:                        return "None";
    }
}

std::string planToRussianText(SubscriptionPlan plan) {
    switch (plan) {
        case SubscriptionPlan::Month:   return "1 месяц";
        case SubscriptionPlan::Quarter: return "3 месяца";
        case SubscriptionPlan::Year:    return "12 месяцев";
        case SubscriptionPlan::None:
        default:                        return "нет подписки";
    }
}

SubscriptionPlan planFromText(const std::string& text) {
    if (text == "Month") {
        return SubscriptionPlan::Month;
    }
    if (text == "Quarter") {
        return SubscriptionPlan::Quarter;
    }
    if (text == "Year") {
        return SubscriptionPlan::Year;
    }
    return SubscriptionPlan::None;
}

int planDurationDays(SubscriptionPlan plan) {
    switch (plan) {
        case SubscriptionPlan::Month:   return 30;
        case SubscriptionPlan::Quarter: return 90;
        case SubscriptionPlan::Year:    return 365;
        case SubscriptionPlan::None:
        default:                        return 0;
    }
}

int planPriceRub(SubscriptionPlan plan) {
    switch (plan) {
        case SubscriptionPlan::Month:   return 399;
        case SubscriptionPlan::Quarter: return 999;
        case SubscriptionPlan::Year:    return 2999;
        case SubscriptionPlan::None:
        default:                        return 0;
    }
}

// ===========================================================================
//  Storage
// ===========================================================================
Storage& Storage::instance() {
    // Локальная статическая переменная: потокобезопасная инициализация по
    // стандарту C++11 и никакого "порядка инициализации" между файлами.
    static Storage storageInstance;
    return storageInstance;
}

Storage::Storage() {
    buildDemoCatalog();
}

void Storage::buildDemoCatalog() {
    // Поля строго в порядке объявления struct Movie (см. Core.h).
    // durationSec: фильм — полная длительность; сериал — длительность одной серии.
    movieCatalog.push_back(Movie{
        1,                                          // id
        "Побег из Шоушенка",                        // title
        false,                                      // isSeries
        1994,                                       // releaseYear
        "драма",                                    // genre
        2 * kSecondsInHour + 22 * kSecondsInMinute, // durationSec (2 ч 22 мин)
        0,                                          // episodeCount
        9.3,                                        // rating
        1,                                          // topRank
        "Банкир Энди Дюфрейн приговорён к двум пожизненным срокам за убийство, которого не совершал. Двадцать лет он методично готовит побег и не теряет надежды.",
        makeTrailerUrl(1),                         // trailerUrl
        makeStreamUrl(false, 1)                    // streamUrl
    });
    movieCatalog.push_back(Movie{
        2,
        "Крёстный отец",
        false,
        1972,
        "криминальная драма",
        2 * kSecondsInHour + 55 * kSecondsInMinute,
        0,
        9.2,
        2,
        "Патриарх мафиозной семьи Вито Корлеоне передаёт дела младшему сыну Майклу. История о власти, верности и цене семьи.",
        makeTrailerUrl(2),
        makeStreamUrl(false, 2)
    });
    movieCatalog.push_back(Movie{
        3,
        "Тёмный рыцарь",
        false,
        2008,
        "боевик",
        2 * kSecondsInHour + 32 * kSecondsInMinute,
        0,
        9.0,
        3,
        "Бэтмен вступает в схватку с Джокером — анархистом, который хочет доказать Готэму, что любой человек ломается.",
        makeTrailerUrl(3),
        makeStreamUrl(false, 3)
    });
    movieCatalog.push_back(Movie{
        4,
        "Криминальное чтиво",
        false,
        1994,
        "криминал",
        2 * kSecondsInHour + 34 * kSecondsInMinute,
        0,
        8.9,
        4,
        "Несколько криминальных историй переплетаются в Лос-Анджелесе: киллеры, боксёр, гангстер и его жена.",
        makeTrailerUrl(4),
        makeStreamUrl(false, 4)
    });
    movieCatalog.push_back(Movie{
        5,
        "Красная жара",
        false,
        1988,
        "боевик, комедия",
        1 * kSecondsInHour + 44 * kSecondsInMinute,
        0,
        7.6,
        0,
        "Советский милиционер Иван Данко приезжает в Чикаго за грузинским наркобароном и получает в напарники болтливого американского детектива.",
        makeTrailerUrl(5),
        makeStreamUrl(false, 5)
    });
    movieCatalog.push_back(Movie{
        6,
        "Рыжая Соня",
        false,
        1985,
        "фэнтези",
        1 * kSecondsInHour + 29 * kSecondsInMinute,
        0,
        6.8,
        0,
        "Рыжеволосая воительница мстит за гибель семьи и сражается с жестокой королевой-колдуньей.",
        makeTrailerUrl(6),
        makeStreamUrl(false, 6)
    });
    movieCatalog.push_back(Movie{
        7,
        "Пятый элемент",
        false,
        1997,
        "фантастика",
        2 * kSecondsInHour + 6 * kSecondsInMinute,
        0,
        7.9,
        0,
        "Таксист Корбен Даллас и рыжеволосая Лилу спасают Землю от абсолютного зла. Фантастика Люка Бессона.",
        makeTrailerUrl(7),
        makeStreamUrl(false, 7)
    });
    movieCatalog.push_back(Movie{
        8,
        "Храбрая сердцем",
        false,
        2012,
        "мультфильм",
        1 * kSecondsInHour + 33 * kSecondsInMinute,
        0,
        8.1,
        0,
        "Принцесса Мерида с огненно-рыжими кудрями нарушает вековую традицию и навлекает на клан проклятие.",
        makeTrailerUrl(8),
        makeStreamUrl(false, 8)
    });
    movieCatalog.push_back(Movie{
        9,
        "Анна",
        false,
        2019,
        "боевик, триллер",
        1 * kSecondsInHour + 58 * kSecondsInMinute,
        0,
        6.6,
        0,
        "Анна становится моделью и одновременно агентом разведки. История о двойной игре, где каждая уступка имеет цену.",
        makeTrailerUrl(9),
        makeStreamUrl(false, 9)
    });
    movieCatalog.push_back(Movie{
        10,
        "Игра престолов",
        true,
        2011,
        "фэнтези, драма",
        57 * kSecondsInMinute,   // длительность одной серии
        73,                      // количество серий
        9.2,
        0,
        "Девять благородных семейств борются за Железный трон Вестероса, пока за Стеной собирается древнее зло.",
        makeTrailerUrl(10),
        makeStreamUrl(true, 10)
    });
    movieCatalog.push_back(Movie{
        11,
        "Секретные материалы",
        true,
        1993,
        "фантастика, детектив",
        45 * kSecondsInMinute,
        218,
        8.6,
        0,
        "Агент ФБР Дана Скалли с рыжими волосами и её напарник Фокс Малдер расследуют паранормальные дела.",
        makeTrailerUrl(11),
        makeStreamUrl(true, 11)
    });
    movieCatalog.push_back(Movie{
        12,
        "Ведьмак",
        true,
        2019,
        "фэнтези, приключения",
        60 * kSecondsInMinute,
        24,
        7.9,
        0,
        "Геральт из Ривии, ведьмак-мутант, охотится на чудовищ в мире, где люди часто страшнее монстров.",
        makeTrailerUrl(12),
        makeStreamUrl(true, 12)
    });
    movieCatalog.push_back(Movie{
        13,
        "Шерлок",
        true,
        2010,
        "детектив",
        88 * kSecondsInMinute,
        13,
        9.1,
        0,
        "Современная версия Холмса: гениальный детектив и врач Ватсон раскрывают преступления Лондона.",
        makeTrailerUrl(13),
        makeStreamUrl(true, 13)
    });
    movieCatalog.push_back(Movie{
        14,
        "Мерлин",
        true,
        2008,
        "фэнтези, приключения",
        45 * kSecondsInMinute,
        65,
        7.9,
        0,
        "Юный волшебник Мерлин скрывает магию при дворе короля Артура и защищает наследника трона от врагов.",
        makeTrailerUrl(14),
        makeStreamUrl(true, 14)
    });
}

void Storage::loadFromDisk() {
    std::lock_guard<std::mutex> guard(dataMutex);

    // Сначала каталог: если администратор менял его, он лежит в catalog.tsv.
    // Прогресс просмотра проверяется уже по актуальному каталогу.
    loadCatalogFromDiskLocked();

    std::ifstream inputFile(kUserDataFileName, std::ios::binary);
    if (!inputFile.is_open()) {
        return;   // файла ещё нет — нормальный первый запуск
    }

    std::string sessionLogin;
    std::string lineText;
    while (std::getline(inputFile, lineText)) {
        if (!lineText.empty() && lineText.back() == '\r') {
            lineText.pop_back();
        }
        if (lineText.empty() || lineText.front() == '#') {
            continue;
        }
        const std::vector<std::string> fields = splitByCharacter(lineText, kFieldSeparator);
        if (fields.empty() || fields.size() < 2) {
            continue;   // битая строка — просто пропускаем
        }

        if (fields[0] == "ACCOUNT") {
            User loadedUser;
            loadedUser.login = findFieldValue(fields, "login");
            loadedUser.displayName = findFieldValue(fields, "displayName");
            loadedUser.passwordHash = findFieldValue(fields, "passwordHash");
            loadedUser.plan = planFromText(findFieldValue(fields, "plan"));
            loadedUser.subscriptionValidUntil = findFieldValue(fields, "validUntil");
            if (loadedUser.login.empty()) {
                continue;
            }
            if (loadedUser.displayName.empty()) {
                loadedUser.displayName = loadedUser.login;
            }
            accounts.push_back(loadedUser);
        } else if (fields[0] == "SESSION") {
            sessionLogin = findFieldValue(fields, "login");
        } else if (fields[0] == "USER") {
            // Совместимость с версией 1 файла: профиль переносится в аккаунт
            // без пароля — пароль задаётся при первом входе в новой версии.
            User legacyUser;
            legacyUser.login = findFieldValue(fields, "login");
            legacyUser.displayName = findFieldValue(fields, "displayName");
            legacyUser.plan = planFromText(findFieldValue(fields, "plan"));
            legacyUser.subscriptionValidUntil = findFieldValue(fields, "validUntil");
            if (!legacyUser.login.empty() && legacyUser.displayName.empty()) {
                legacyUser.displayName = legacyUser.login;
            }
            if (!legacyUser.login.empty()) {
                accounts.push_back(legacyUser);
                sessionLogin = legacyUser.login;
            }
        } else if (fields[0] == "PROGRESS") {
            WatchProgress loadedProgress;
            loadedProgress.login = findFieldValue(fields, "login");
            loadedProgress.movieId = parseIntegerText(findFieldValue(fields, "movieId"), 0);
            loadedProgress.lastPositionSec = parseIntegerText(findFieldValue(fields, "lastPositionSec"), 0);
            loadedProgress.updatedAt = findFieldValue(fields, "updatedAt");
            if (loadedProgress.login.empty()) {
                loadedProgress.login = kGuestAccountLogin;   // прогресс из версии 1
            }
            if (loadedProgress.movieId <= 0 || loadedProgress.lastPositionSec < 0) {
                continue;
            }
            if (findMovieLocked(loadedProgress.movieId) == nullptr) {
                continue;   // фильма нет в каталоге — запись бесполезна
            }
            watchProgressList.push_back(loadedProgress);
        }
    }

    // Восстанавливаем активную сессию: вход не сбрасывается после перезапуска.
    if (!sessionLogin.empty()) {
        const User* sessionAccount = findAccountLocked(sessionLogin);
        if (sessionAccount != nullptr) {
            currentUser = *sessionAccount;
            currentUser.isLoggedIn = true;
        }
    }
}

User Storage::getUserProfile() const {
    std::lock_guard<std::mutex> guard(dataMutex);
    return currentUser;
}

// ---------------------------------------------------------------------------
//  THROW №1 и №2 для задания преподавателя находятся в этом методе:
//  если логин пуст — std::invalid_argument, если не удалось записать файл —
//  std::runtime_error. Ловит блок catch из AccountCatch.inc / PaymentCatch.inc.
// ---------------------------------------------------------------------------
void Storage::saveUserProfile(const User& userProfile) {
    std::lock_guard<std::mutex> guard(dataMutex);

    if (trimText(userProfile.login).empty()) {
        throw std::invalid_argument("профиль нельзя сохранить без логина (поле login пустое)");
    }
    if (userProfile.login.size() < 3) {
        throw std::invalid_argument("логин короче 3 символов: " + userProfile.login);
    }

    User profileToStore = userProfile;
    profileToStore.isLoggedIn = true;
    if (trimText(profileToStore.displayName).empty()) {
        profileToStore.displayName = profileToStore.login;
    }
    if (profileToStore.plan == SubscriptionPlan::None) {
        profileToStore.subscriptionValidUntil.clear();
    }

    currentUser = profileToStore;

    // Держим запись в списке аккаунтов в актуальном состоянии (тариф, имя, пароль).
    User* storedAccount = findAccountMutableLocked(profileToStore.login);
    if (storedAccount != nullptr) {
        storedAccount->displayName = profileToStore.displayName;
        storedAccount->plan = profileToStore.plan;
        storedAccount->subscriptionValidUntil = profileToStore.subscriptionValidUntil;
        if (!profileToStore.passwordHash.empty()) {
            storedAccount->passwordHash = profileToStore.passwordHash;
        }
    }

    writeUserDataFileLocked();   // может выбросить std::runtime_error
}

// ---------------------------------------------------------------------------
//  Регистрация, вход и выход. Исключений здесь нет: результат возвращается
//  через bool + текст ошибки (чтобы блоков try/catch осталось ровно три).
// ---------------------------------------------------------------------------
bool Storage::hasAccount(const std::string& login) const {
    std::lock_guard<std::mutex> guard(dataMutex);
    return findAccountLocked(login) != nullptr;
}

int Storage::getAccountCount() const {
    std::lock_guard<std::mutex> guard(dataMutex);
    return static_cast<int>(accounts.size());
}

bool Storage::registerAccount(const std::string& login, const std::string& displayName,
                              const std::string& passwordHash, std::string& errorMessage) {
    std::lock_guard<std::mutex> guard(dataMutex);

    if (findAccountLocked(login) != nullptr) {
        errorMessage = "такой аккаунт уже существует";
        return false;
    }

    User newAccount;
    newAccount.login = login;
    newAccount.displayName = trimText(displayName).empty() ? login : displayName;
    newAccount.passwordHash = passwordHash;
    newAccount.isLoggedIn = true;
    accounts.push_back(newAccount);

    currentUser = newAccount;
    writeUserDataFileNoThrowLocked();   // не критично, если не запишется
    return true;
}

bool Storage::authenticateAccount(const std::string& login, const std::string& passwordHash,
                                  std::string& errorMessage) {
    std::lock_guard<std::mutex> guard(dataMutex);

    User* storedAccount = findAccountMutableLocked(login);
    if (storedAccount == nullptr) {
        errorMessage = "неверный логин или пароль";
        return false;
    }
    if (!storedAccount->passwordHash.empty() && storedAccount->passwordHash != passwordHash) {
        errorMessage = "неверный логин или пароль";
        return false;
    }
    // Пустой хеш = профиль из версии 1: пароль, введённый сейчас, становится паролем аккаунта.
    const bool isLegacyAccount = storedAccount->passwordHash.empty();
    storedAccount->passwordHash = passwordHash;

    currentUser = *storedAccount;
    currentUser.isLoggedIn = true;
    writeUserDataFileNoThrowLocked();

    if (isLegacyAccount) {
        errorMessage = "пароль для профиля из предыдущей версии сохранён";
    }
    return true;
}

void Storage::logoutAccount() {
    std::lock_guard<std::mutex> guard(dataMutex);
    currentUser = User();
    writeUserDataFileNoThrowLocked();
}

bool Storage::hasActiveSubscription() const {
    std::lock_guard<std::mutex> guard(dataMutex);
    if (currentUser.plan == SubscriptionPlan::None) {
        return false;
    }
    return isDateNotExpired(currentUser.subscriptionValidUntil);
}

std::vector<Movie> Storage::getMovieCatalog() const {
    std::lock_guard<std::mutex> guard(dataMutex);
    return movieCatalog;
}

std::optional<Movie> Storage::findMovie(int movieId) const {
    std::lock_guard<std::mutex> guard(dataMutex);
    const Movie* foundMovie = findMovieLocked(movieId);
    if (foundMovie == nullptr) {
        return std::nullopt;
    }
    return *foundMovie;
}

std::vector<Movie> Storage::getTop250Slice() const {
    std::lock_guard<std::mutex> guard(dataMutex);

    std::vector<Movie> rankedMovies;
    for (const Movie& movie : movieCatalog) {
        if (movie.topRank > 0) {
            rankedMovies.push_back(movie);
        }
    }
    std::sort(rankedMovies.begin(), rankedMovies.end(), [](const Movie& firstMovie, const Movie& secondMovie) {
        return firstMovie.topRank < secondMovie.topRank;
    });
    if (rankedMovies.size() > static_cast<std::size_t>(kTop250SliceSize)) {
        rankedMovies.resize(static_cast<std::size_t>(kTop250SliceSize));
    }
    return rankedMovies;
}

std::optional<WatchProgress> Storage::findWatchProgress(int movieId) const {
    std::lock_guard<std::mutex> guard(dataMutex);
    return findWatchProgressLocked(movieId);
}

std::vector<WatchProgress> Storage::getWatchHistory() const {
    std::lock_guard<std::mutex> guard(dataMutex);

    // У каждого аккаунта своя история: отдаём только записи текущего входа.
    const std::string ownerLogin = progressOwnerLocked();
    std::vector<WatchProgress> accountHistory;
    for (const WatchProgress& progress : watchProgressList) {
        if (progress.login == ownerLogin) {
            accountHistory.push_back(progress);
        }
    }
    return accountHistory;
}

// ---------------------------------------------------------------------------
//  THROW №3: отрицательная позиция просмотра — std::invalid_argument.
//  Именно это проверяет пункт «9 — тест ошибки» в Catalog.cpp:
//  позиция ставится в -1, Core.cpp бросает исключение,
//  его ловит блок catch из CatalogCatch.inc.
// ---------------------------------------------------------------------------
void Storage::saveWatchProgress(const WatchProgress& progress) {
    std::lock_guard<std::mutex> guard(dataMutex);

    if (progress.lastPositionSec < 0) {
        throw std::invalid_argument("позиция просмотра не может быть отрицательной: lastPositionSec = "
                                    + std::to_string(progress.lastPositionSec));
    }
    const Movie* movieToSave = findMovieLocked(progress.movieId);
    if (movieToSave == nullptr) {
        throw std::invalid_argument("в каталоге нет фильма с id = " + std::to_string(progress.movieId));
    }

    WatchProgress progressToStore = progress;
    progressToStore.login = progressOwnerLocked();   // чей это прогресс
    if (progressToStore.lastPositionSec > movieToSave->durationSec) {
        progressToStore.lastPositionSec = movieToSave->durationSec;   // не выходим за конец фильма
    }
    if (progressToStore.updatedAt.empty()) {
        progressToStore.updatedAt = currentTimestamp();
    }

    const auto existingProgress = std::find_if(watchProgressList.begin(), watchProgressList.end(),
        [&progressToStore](const WatchProgress& storedProgress) {
            return storedProgress.movieId == progressToStore.movieId
                   && storedProgress.login == progressToStore.login;
        });
    if (existingProgress != watchProgressList.end()) {
        *existingProgress = progressToStore;
    } else {
        watchProgressList.push_back(progressToStore);
    }

    writeUserDataFileLocked();   // может выбросить std::runtime_error
}

int Storage::getTotalWatchedSeconds() const {
    std::lock_guard<std::mutex> guard(dataMutex);
    const std::string ownerLogin = progressOwnerLocked();
    int totalSeconds = 0;
    for (const WatchProgress& progress : watchProgressList) {
        if (progress.login == ownerLogin) {
            totalSeconds += progress.lastPositionSec;
        }
    }
    return totalSeconds;
}

// ---------------------------------------------------------------------------
//  THROW: не удалось записать файл — std::runtime_error.
// ---------------------------------------------------------------------------
void Storage::flushToDisk() {
    std::lock_guard<std::mutex> guard(dataMutex);
    writeUserDataFileLocked();
}

void Storage::flushToDiskNoThrow() noexcept {
    std::lock_guard<std::mutex> guard(dataMutex);
    writeUserDataFileNoThrowLocked();
}

// Логин-владелец прогресса: текущий аккаунт или гость.
std::string Storage::progressOwnerLocked() const {
    return currentUser.login.empty() ? std::string(kGuestAccountLogin) : currentUser.login;
}

const User* Storage::findAccountLocked(const std::string& login) const {
    const auto foundIterator = std::find_if(accounts.begin(), accounts.end(),
        [&login](const User& account) {
            return account.login == login;
        });
    if (foundIterator == accounts.end()) {
        return nullptr;
    }
    return &(*foundIterator);
}

User* Storage::findAccountMutableLocked(const std::string& login) {
    const auto foundIterator = std::find_if(accounts.begin(), accounts.end(),
        [&login](const User& account) {
            return account.login == login;
        });
    if (foundIterator == accounts.end()) {
        return nullptr;
    }
    return &(*foundIterator);
}

const Movie* Storage::findMovieLocked(int movieId) const {
    const auto foundIterator = std::find_if(movieCatalog.begin(), movieCatalog.end(),
        [movieId](const Movie& movie) {
            return movie.id == movieId;
        });
    if (foundIterator == movieCatalog.end()) {
        return nullptr;
    }
    return &(*foundIterator);
}

std::optional<WatchProgress> Storage::findWatchProgressLocked(int movieId) const {
    const std::string ownerLogin = progressOwnerLocked();
    const auto foundIterator = std::find_if(watchProgressList.begin(), watchProgressList.end(),
        [movieId, &ownerLogin](const WatchProgress& progress) {
            return progress.movieId == movieId && progress.login == ownerLogin;
        });
    if (foundIterator == watchProgressList.end()) {
        return std::nullopt;
    }
    return *foundIterator;
}

std::string Storage::serializeUserDataLocked() const {
    std::ostringstream payload;
    payload << "# " << kApplicationName << " userdata, format version " << kUserDataFormatVersion << "\n";

    for (const User& account : accounts) {
        payload << "ACCOUNT"
                << kFieldSeparator << "login=" << sanitizeFieldValue(account.login)
                << kFieldSeparator << "displayName=" << sanitizeFieldValue(account.displayName)
                << kFieldSeparator << "passwordHash=" << sanitizeFieldValue(account.passwordHash)
                << kFieldSeparator << "plan=" << planToText(account.plan)
                << kFieldSeparator << "validUntil=" << sanitizeFieldValue(account.subscriptionValidUntil)
                << "\n";
    }
    if (!currentUser.login.empty()) {
        payload << "SESSION" << kFieldSeparator << "login=" << sanitizeFieldValue(currentUser.login) << "\n";
    }
    for (const WatchProgress& progress : watchProgressList) {
        payload << "PROGRESS"
                << kFieldSeparator << "login=" << sanitizeFieldValue(progress.login)
                << kFieldSeparator << "movieId=" << progress.movieId
                << kFieldSeparator << "lastPositionSec=" << progress.lastPositionSec
                << kFieldSeparator << "updatedAt=" << sanitizeFieldValue(progress.updatedAt)
                << "\n";
    }
    return payload.str();
}

void Storage::writeUserDataFileLocked() const {
    std::string errorMessage;
    if (!writeTextFileAtomically(kUserDataFileName, serializeUserDataLocked(), errorMessage)) {
        throw std::runtime_error(errorMessage);
    }
}

void Storage::writeUserDataFileNoThrowLocked() const noexcept {
    std::string errorMessage;
    // Результат намеренно игнорируется: этот вариант вызывается из обработчика
    // консольных сигналов и при выходе, где исключения недопустимы.
    (void)writeTextFileAtomically(kUserDataFileName, serializeUserDataLocked(), errorMessage);
}

// ===========================================================================
//  Каталог и панель администратора (файл catalog.tsv)
//
//  Логика простая и предсказуемая:
//    * пока администратор ничего не менял, работает встроенный демо-каталог;
//    * после первого изменения весь каталог сохраняется в catalog.tsv;
//    * при следующем запуске каталог читается из catalog.tsv.
//  Исключения здесь не используются (методы возвращают bool + текст ошибки),
//  чтобы число блоков try/catch в проекте осталось ровно три.
// ===========================================================================
void Storage::loadCatalogFromDiskLocked() {
    std::ifstream inputFile(kCatalogFileName, std::ios::binary);
    if (!inputFile.is_open()) {
        return;   // файла нет — остаётся встроенный демо-каталог
    }

    std::vector<Movie> loadedMovies;
    std::string lineText;
    while (std::getline(inputFile, lineText)) {
        if (!lineText.empty() && lineText.back() == '\r') {
            lineText.pop_back();
        }
        if (lineText.empty() || lineText.front() == '#') {
            continue;
        }
        const std::vector<std::string> fields = splitByCharacter(lineText, kFieldSeparator);
        if (fields.empty() || fields[0] != "MOVIE") {
            continue;   // битая строка — пропускаем
        }

        Movie loadedMovie;
        loadedMovie.id = parseIntegerText(findFieldValue(fields, "id"), 0);
        loadedMovie.title = findFieldValue(fields, "title");
        loadedMovie.isSeries = parseIntegerText(findFieldValue(fields, "isSeries"), 0) != 0;
        loadedMovie.releaseYear = parseIntegerText(findFieldValue(fields, "releaseYear"), 0);
        loadedMovie.genre = findFieldValue(fields, "genre");
        loadedMovie.durationSec = parseIntegerText(findFieldValue(fields, "durationSec"), 0);
        loadedMovie.episodeCount = parseIntegerText(findFieldValue(fields, "episodeCount"), 0);
        loadedMovie.rating = parseDecimalText(findFieldValue(fields, "rating"), 0.0);
        loadedMovie.topRank = parseIntegerText(findFieldValue(fields, "topRank"), 0);
        loadedMovie.description = findFieldValue(fields, "description");
        loadedMovie.trailerUrl = findFieldValue(fields, "trailerUrl");
        loadedMovie.streamUrl = findFieldValue(fields, "streamUrl");

        if (loadedMovie.id <= 0 || loadedMovie.title.empty() || loadedMovie.durationSec <= 0) {
            continue;   // без названия и длительности запись бесполезна
        }
        if (loadedMovie.trailerUrl.empty()) {
            loadedMovie.trailerUrl = makeTrailerUrl(loadedMovie.id);
        }
        if (loadedMovie.streamUrl.empty()) {
            loadedMovie.streamUrl = makeStreamUrl(loadedMovie.isSeries, loadedMovie.id);
        }
        loadedMovies.push_back(loadedMovie);
    }

    if (!loadedMovies.empty()) {
        movieCatalog = loadedMovies;
    }
}

std::string Storage::serializeCatalogLocked() const {
    std::ostringstream payload;
    payload << "# " << kApplicationName << " catalog, format version " << kUserDataFormatVersion << "\n";
    for (const Movie& movie : movieCatalog) {
        payload << "MOVIE"
                << kFieldSeparator << "id=" << movie.id
                << kFieldSeparator << "title=" << sanitizeFieldValue(movie.title)
                << kFieldSeparator << "isSeries=" << (movie.isSeries ? 1 : 0)
                << kFieldSeparator << "releaseYear=" << movie.releaseYear
                << kFieldSeparator << "genre=" << sanitizeFieldValue(movie.genre)
                << kFieldSeparator << "durationSec=" << movie.durationSec
                << kFieldSeparator << "episodeCount=" << movie.episodeCount
                << kFieldSeparator << "rating=" << std::fixed << std::setprecision(1) << movie.rating
                << kFieldSeparator << "topRank=" << movie.topRank
                << kFieldSeparator << "description=" << sanitizeFieldValue(movie.description)
                << kFieldSeparator << "trailerUrl=" << sanitizeFieldValue(movie.trailerUrl)
                << kFieldSeparator << "streamUrl=" << sanitizeFieldValue(movie.streamUrl)
                << "\n";
    }
    return payload.str();
}

bool Storage::saveCatalogLocked(std::string& errorMessage) const {
    return writeTextFileAtomically(kCatalogFileName, serializeCatalogLocked(), errorMessage);
}

int Storage::makeNextMovieIdLocked() const {
    int maximumId = 0;
    for (const Movie& movie : movieCatalog) {
        maximumId = std::max(maximumId, movie.id);
    }
    return maximumId + 1;
}

int Storage::makeNextMovieId() const {
    std::lock_guard<std::mutex> guard(dataMutex);
    return makeNextMovieIdLocked();
}

bool Storage::addMovie(const Movie& movie, std::string& errorMessage) {
    std::lock_guard<std::mutex> guard(dataMutex);

    Movie movieToStore = movie;
    if (movieToStore.id <= 0) {
        movieToStore.id = makeNextMovieIdLocked();
    }
    if (findMovieLocked(movieToStore.id) != nullptr) {
        errorMessage = "в каталоге уже есть фильм с id = " + std::to_string(movieToStore.id);
        return false;
    }
    if (movieToStore.trailerUrl.empty()) {
        movieToStore.trailerUrl = makeTrailerUrl(movieToStore.id);
    }
    if (movieToStore.streamUrl.empty()) {
        movieToStore.streamUrl = makeStreamUrl(movieToStore.isSeries, movieToStore.id);
    }

    movieCatalog.push_back(movieToStore);
    if (!saveCatalogLocked(errorMessage)) {
        movieCatalog.pop_back();   // откат: память и файл не должны разъезжаться
        return false;
    }
    return true;
}

bool Storage::updateMovie(const Movie& movie, std::string& errorMessage) {
    std::lock_guard<std::mutex> guard(dataMutex);

    const auto foundIterator = std::find_if(movieCatalog.begin(), movieCatalog.end(),
        [&movie](const Movie& catalogMovie) {
            return catalogMovie.id == movie.id;
        });
    if (foundIterator == movieCatalog.end()) {
        errorMessage = "в каталоге нет фильма с id = " + std::to_string(movie.id);
        return false;
    }

    const Movie previousMovie = *foundIterator;
    *foundIterator = movie;
    if (!saveCatalogLocked(errorMessage)) {
        *foundIterator = previousMovie;
        return false;
    }
    return true;
}

bool Storage::deleteMovie(int movieId, std::string& errorMessage) {
    std::lock_guard<std::mutex> guard(dataMutex);

    if (movieCatalog.size() <= 1) {
        errorMessage = "нельзя удалить последний фильм каталога";
        return false;
    }
    const auto foundIterator = std::find_if(movieCatalog.begin(), movieCatalog.end(),
        [movieId](const Movie& catalogMovie) {
            return catalogMovie.id == movieId;
        });
    if (foundIterator == movieCatalog.end()) {
        errorMessage = "в каталоге нет фильма с id = " + std::to_string(movieId);
        return false;
    }

    const std::size_t removedIndex = static_cast<std::size_t>(foundIterator - movieCatalog.begin());
    const Movie removedMovie = *foundIterator;
    movieCatalog.erase(foundIterator);
    if (!saveCatalogLocked(errorMessage)) {
        movieCatalog.insert(movieCatalog.begin() + static_cast<std::ptrdiff_t>(removedIndex), removedMovie);
        return false;
    }

    // Прогресс удалённого фильма больше не нужен: чистим и память, и userdata.tsv.
    watchProgressList.erase(std::remove_if(watchProgressList.begin(), watchProgressList.end(),
        [movieId](const WatchProgress& progress) {
            return progress.movieId == movieId;
        }), watchProgressList.end());
    writeUserDataFileNoThrowLocked();
    return true;
}

// ===========================================================================
//  Консоль: тема, рамки, таблицы, сообщения
// ===========================================================================
void enableVirtualTerminal() {
#ifdef _WIN32
    // UTF-8 и для вывода, и для ввода (чтобы русские названия читались/писались).
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    // Главное: включаем обработку ANSI escape-последовательностей (VT100).
    HANDLE outputHandle = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD currentMode = 0;
    if (outputHandle != INVALID_HANDLE_VALUE && GetConsoleMode(outputHandle, &currentMode) != 0) {
        SetConsoleMode(outputHandle, currentMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING | ENABLE_PROCESSED_OUTPUT);
    }
    SetConsoleTitleW(L"RedHeadSound — онлайн-кинотеатр");
#endif
}

void clearScreen() {
    std::cout << RHS_CLEAR_SCREEN << RHS_COLOR_DARK_BG << RHS_COLOR_WHITE << std::flush;
}

// ---------------------------------------------------------------------------
//  Ширина строки в символах: ANSI-последовательности не считаются,
//  а кириллица и рамки занимают ровно одну колонку (в UTF-8 это 2—3 байта).
// ---------------------------------------------------------------------------
std::size_t displayWidth(const std::string& text) {
    std::size_t width = 0;
    std::size_t index = 0;
    while (index < text.size()) {
        const unsigned char symbol = static_cast<unsigned char>(text[index]);
        if (symbol == 0x1B) {                       // escape: пропускаем до 'm'
            const std::size_t escapeEnd = text.find('m', index);
            index = (escapeEnd == std::string::npos) ? text.size() : escapeEnd + 1;
            continue;
        }
        if ((symbol & 0xC0) != 0x80) {              // первый байт символа UTF-8
            ++width;
        }
        ++index;
    }
    return width;
}

std::string repeatText(const std::string& piece, std::size_t count) {
    std::string repeated;
    repeated.reserve(piece.size() * count);
    for (std::size_t index = 0; index < count; ++index) {
        repeated += piece;
    }
    return repeated;
}

std::string padRight(const std::string& text, std::size_t targetWidth) {
    const std::size_t textWidth = displayWidth(text);
    if (textWidth >= targetWidth) {
        return text;
    }
    return text + std::string(targetWidth - textWidth, ' ');
}

std::string fitWidth(const std::string& text, std::size_t targetWidth) {
    if (displayWidth(text) <= targetWidth) {
        return padRight(text, targetWidth);
    }
    std::string shortenedText;
    std::size_t index = 0;
    std::size_t writtenWidth = 0;
    while (index < text.size() && writtenWidth + 1 < targetWidth) {
        const unsigned char symbol = static_cast<unsigned char>(text[index]);
        if (symbol == 0x1B) {
            const std::size_t escapeEnd = text.find('m', index);
            if (escapeEnd == std::string::npos) {
                break;
            }
            shortenedText.append(text, index, escapeEnd + 1 - index);
            index = escapeEnd + 1;
            continue;
        }
        shortenedText.push_back(text[index]);
        if ((symbol & 0xC0) != 0x80) {
            ++writtenWidth;
        }
        ++index;
    }
    shortenedText += "…";
    return padRight(shortenedText, targetWidth);
}

namespace {

// Строка статуса: гость или «Имя · @логин · подписка».
std::string buildUserStatusText(const User& userProfile) {
    std::ostringstream status;
    if (!userProfile.isLoggedIn) {
        status << RHS_COLOR_YELLOW << "гость" << RHS_COLOR_RESET
               << RHS_COLOR_GRAY << "  ·  вход не выполнен" << RHS_COLOR_RESET;
        return status.str();
    }
    status << RHS_COLOR_BRIGHT_RED << userProfile.displayName << RHS_COLOR_RESET
           << RHS_COLOR_GRAY << "  ·  @" << userProfile.login << RHS_COLOR_RESET;

    if (userProfile.plan != SubscriptionPlan::None && isDateNotExpired(userProfile.subscriptionValidUntil)) {
        const int daysLeft = daysRemainingUntil(userProfile.subscriptionValidUntil);
        status << RHS_COLOR_GRAY << "  ·  " << RHS_COLOR_RESET
               << RHS_COLOR_GREEN << "● подписка «" << planToRussianText(userProfile.plan) << "»";
        if (daysLeft > 0) {
            status << ", " << daysLeft << " дн.";
        } else {
            status << ", истекает сегодня";
        }
        status << RHS_COLOR_RESET;
    } else {
        status << RHS_COLOR_GRAY << "  ·  " << RHS_COLOR_RESET
               << RHS_COLOR_YELLOW << "○ подписка не активна" << RHS_COLOR_RESET;
    }
    return status.str();
}

// Перенос текста по словам под заданную ширину в символах.
std::vector<std::string> wrapTextToWidth(const std::string& text, std::size_t maximumWidth) {
    std::vector<std::string> lines;
    std::istringstream words(text);
    std::string currentLine;
    std::string nextWord;
    while (words >> nextWord) {
        const std::string candidate = currentLine.empty() ? nextWord : currentLine + ' ' + nextWord;
        if (displayWidth(candidate) <= maximumWidth) {
            currentLine = candidate;
        } else {
            if (!currentLine.empty()) {
                lines.push_back(currentLine);
            }
            currentLine = nextWord;
        }
    }
    if (!currentLine.empty()) {
        lines.push_back(currentLine);
    }
    if (lines.empty()) {
        lines.push_back(std::string());
    }
    return lines;
}

} // anonymous namespace

// ---------------------------------------------------------------------------
//  Рамки и строки меню
// ---------------------------------------------------------------------------
void printSeparator(char symbol, int length) {
    const int safeLength = length > 0 ? length : kScreenWidth - 2;
    const char* piece = (symbol == '=') ? "═" : "─";
    std::cout << "  " << RHS_COLOR_DEEP_RED << repeatText(piece, static_cast<std::size_t>(safeLength))
              << RHS_COLOR_RESET << std::endl;
}

void printBoxTop(const std::string& title) {
    const std::size_t insideWidth = static_cast<std::size_t>(kScreenWidth) - 2;
    std::cout << RHS_COLOR_DEEP_RED << "╔" << repeatText("═", insideWidth) << "╗"
              << RHS_COLOR_RESET << std::endl;
    if (!title.empty()) {
        printBoxLine(std::string(RHS_COLOR_BRIGHT_RED) + RHS_COLOR_BOLD + title + RHS_COLOR_RESET);
        printBoxSeparator();
    }
}

void printBoxSeparator() {
    const std::size_t insideWidth = static_cast<std::size_t>(kScreenWidth) - 2;
    std::cout << RHS_COLOR_DEEP_RED << "╠" << repeatText("═", insideWidth) << "╣"
              << RHS_COLOR_RESET << std::endl;
}

void printBoxBottom() {
    const std::size_t insideWidth = static_cast<std::size_t>(kScreenWidth) - 2;
    std::cout << RHS_COLOR_DEEP_RED << "╚" << repeatText("═", insideWidth) << "╝"
              << RHS_COLOR_RESET << std::endl;
}

void printBoxLine(const std::string& coloredText) {
    const std::size_t insideWidth = static_cast<std::size_t>(kScreenWidth) - 2;
    const std::size_t textWidth = displayWidth(coloredText);
    const std::size_t padding = (insideWidth > textWidth + 1) ? insideWidth - textWidth - 1 : 0;
    std::cout << RHS_COLOR_DEEP_RED << "║" << RHS_COLOR_RESET << ' ' << coloredText
              << std::string(padding, ' ') << RHS_COLOR_DEEP_RED << "║" << RHS_COLOR_RESET << std::endl;
}

void printBoxMenuItem(int key, const std::string& caption, const std::string& hint) {
    std::ostringstream line;
    line << RHS_COLOR_RED << RHS_COLOR_BOLD << '[' << key << ']' << RHS_COLOR_RESET << ' '
         << RHS_COLOR_WHITE << padRight(caption, static_cast<std::size_t>(kMenuCaptionWidth))
         << RHS_COLOR_RESET;
    if (!hint.empty()) {
        line << RHS_COLOR_GRAY << hint << RHS_COLOR_RESET;
    }
    printBoxLine(line.str());
}

void printBoxHint(const std::string& hintText) {
    printBoxLine(std::string(RHS_COLOR_GRAY) + hintText + RHS_COLOR_RESET);
}

// ---------------------------------------------------------------------------
//  Шапка, заголовок экрана, подсказки
// ---------------------------------------------------------------------------
void printAppHeader() {
    clearScreen();
    const User userProfile = Storage::instance().getUserProfile();

    printBoxTop();
    printBoxLine(std::string(RHS_COLOR_RED) + RHS_COLOR_BOLD + "● RedHeadSound" + RHS_COLOR_RESET
                 + RHS_COLOR_GRAY + "  ·  " + kApplicationTagline + RHS_COLOR_RESET);
    printBoxSeparator();
    printBoxLine(buildUserStatusText(userProfile));
    printBoxBottom();
}

void printScreenTitle(const std::string& screenTitle, const std::string& screenSubtitle) {
    std::cout << std::endl << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << screenTitle << RHS_COLOR_RESET;
    if (!screenSubtitle.empty()) {
        std::cout << RHS_COLOR_GRAY << "  ·  " << screenSubtitle << RHS_COLOR_RESET;
    }
    std::cout << std::endl;
    printSeparator('-');
}

void printScreenFooter(const std::string& hintText) {
    std::cout << "  " << RHS_COLOR_GRAY << hintText << RHS_COLOR_RESET << std::endl;
}

void printChoicePrompt() {
    std::cout << "\n  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "Ваш выбор: "
              << RHS_COLOR_RESET << std::flush;
}

void printUserStatusLine(const User& userProfile) {
    std::cout << "  " << buildUserStatusText(userProfile) << std::endl;
}

void printMessageSuccess(const std::string& text) {
    std::cout << "  " << RHS_COLOR_GREEN << "✓ " << text << RHS_COLOR_RESET << std::endl;
}

void printMessageError(const std::string& text) {
    std::cout << "  " << RHS_COLOR_RED << "✗ " << text << RHS_COLOR_RESET << std::endl;
}

void printMessageWarning(const std::string& text) {
    std::cout << "  " << RHS_COLOR_YELLOW << "! " << text << RHS_COLOR_RESET << std::endl;
}

void printMessageInfo(const std::string& text) {
    std::cout << "  " << RHS_COLOR_GRAY << "· " << text << RHS_COLOR_RESET << std::endl;
}

// ---------------------------------------------------------------------------
//  Полосы прогресса
// ---------------------------------------------------------------------------
std::string makeProgressBarText(int currentPositionSec, int totalPositionSec) {
    const int safeTotalSec = totalPositionSec > 0 ? totalPositionSec : 1;
    const int clampedPositionSec = std::clamp(currentPositionSec, 0, safeTotalSec);
    const long long positionShare = static_cast<long long>(clampedPositionSec) * kProgressBarWidth;
    const int filledWidth = static_cast<int>(positionShare / safeTotalSec);
    const int emptyWidth = kProgressBarWidth - filledWidth;
    const long long percentShare = static_cast<long long>(clampedPositionSec) * 100;

    std::ostringstream bar;
    bar << RHS_COLOR_RED << repeatText("█", static_cast<std::size_t>(filledWidth))
        << RHS_COLOR_DEEP_RED << repeatText("░", static_cast<std::size_t>(emptyWidth))
        << RHS_COLOR_RESET << ' '
        << RHS_COLOR_WHITE << formatDuration(clampedPositionSec) << RHS_COLOR_RESET
        << RHS_COLOR_GRAY << " / " << formatDuration(safeTotalSec) << RHS_COLOR_RESET
        << RHS_COLOR_BRIGHT_RED << "  " << static_cast<int>(percentShare / safeTotalSec) << '%'
        << RHS_COLOR_RESET;
    return bar.str();
}

std::string makeCompactProgressText(int currentPositionSec, int totalPositionSec) {
    constexpr int kCompactWidth = 10;
    const int safeTotalSec = totalPositionSec > 0 ? totalPositionSec : 1;
    const int clampedPositionSec = std::clamp(currentPositionSec, 0, safeTotalSec);
    const int filledWidth = static_cast<int>((static_cast<long long>(clampedPositionSec) * kCompactWidth) / safeTotalSec);
    const int percentValue = static_cast<int>((static_cast<long long>(clampedPositionSec) * 100) / safeTotalSec);

    std::ostringstream bar;
    bar << RHS_COLOR_RED << repeatText("█", static_cast<std::size_t>(filledWidth))
        << RHS_COLOR_DEEP_RED << repeatText("░", static_cast<std::size_t>(kCompactWidth - filledWidth))
        << RHS_COLOR_RESET << RHS_COLOR_GRAY << ' ' << percentValue << '%';
    return bar.str();
}

void printProgressBar(int currentPositionSec, int totalPositionSec) {
    std::cout << "  " << makeProgressBarText(currentPositionSec, totalPositionSec) << std::endl;
}

std::string movieKindLabel(const Movie& movie) {
    return movie.isSeries ? "[сериал]" : "[фильм] ";
}

// ---------------------------------------------------------------------------
//  Карточка фильма
// ---------------------------------------------------------------------------
void printMovieCard(const Movie& movie) {
    const std::size_t insideWidth = static_cast<std::size_t>(kScreenWidth) - 2;
    const std::size_t contentWidth = insideWidth - 4;

    printBoxTop();
    {
        std::ostringstream titleLine;
        titleLine << RHS_COLOR_BRIGHT_RED << RHS_COLOR_BOLD
                  << fitWidth(movie.title, contentWidth - 8) << RHS_COLOR_RESET
                  << RHS_COLOR_GRAY << "  (" << movie.releaseYear << ")" << RHS_COLOR_RESET;
        printBoxLine(titleLine.str());
    }
    {
        std::ostringstream metaLine;
        metaLine << RHS_COLOR_RED << movieKindLabel(movie) << RHS_COLOR_RESET
                 << RHS_COLOR_GRAY << "  " << movie.genre << RHS_COLOR_RESET
                 << RHS_COLOR_GRAY << "  ·  рейтинг " << RHS_COLOR_RESET
                 << RHS_COLOR_YELLOW << std::fixed << std::setprecision(1) << movie.rating
                 << std::defaultfloat << RHS_COLOR_RESET;
        if (movie.topRank > 0) {
            metaLine << RHS_COLOR_GRAY << "  ·  Топ-250 #" << movie.topRank << RHS_COLOR_RESET;
        }
        printBoxLine(metaLine.str());
    }
    {
        std::ostringstream lengthLine;
        if (movie.isSeries) {
            lengthLine << RHS_COLOR_GRAY << "серий: " << RHS_COLOR_WHITE << movie.episodeCount
                       << RHS_COLOR_GRAY << "  ·  серия: " << RHS_COLOR_WHITE
                       << formatDuration(movie.durationSec) << RHS_COLOR_RESET;
        } else {
            lengthLine << RHS_COLOR_GRAY << "длительность: " << RHS_COLOR_WHITE
                       << formatDuration(movie.durationSec) << RHS_COLOR_RESET;
        }
        printBoxLine(lengthLine.str());
    }

    printBoxSeparator();
    for (const std::string& descriptionLine : wrapTextToWidth(movie.description, contentWidth)) {
        printBoxLine(std::string(RHS_COLOR_WHITE) + descriptionLine + RHS_COLOR_RESET);
    }

    printBoxSeparator();
    printBoxLine(std::string(RHS_COLOR_GRAY) + "трейлер   " + RHS_COLOR_RESET
                 + RHS_COLOR_WHITE + fitWidth(movie.trailerUrl, contentWidth - 10) + RHS_COLOR_RESET);
    printBoxLine(std::string(RHS_COLOR_GRAY) + "поток     " + RHS_COLOR_RESET
                 + RHS_COLOR_WHITE + fitWidth(movie.streamUrl, contentWidth - 10) + RHS_COLOR_RESET);

    printBoxSeparator();
    const std::optional<WatchProgress> savedProgress = Storage::instance().findWatchProgress(movie.id);
    if (savedProgress.has_value() && savedProgress->lastPositionSec > 0) {
        printBoxLine(std::string(RHS_COLOR_WHITE) + "смотрели  " + RHS_COLOR_RESET
                     + makeProgressBarText(savedProgress->lastPositionSec, movie.durationSec));
    } else {
        printBoxLine(std::string(RHS_COLOR_GRAY) + "прогресс нетронут — самое время начать" + RHS_COLOR_RESET);
    }
    printBoxBottom();
}

// ---------------------------------------------------------------------------
//  Таблица каталога
// ---------------------------------------------------------------------------
void printMovieTable(const std::vector<Movie>& movies) {
    if (movies.empty()) {
        printMessageWarning("Ничего не найдено.");
        return;
    }

    std::cout << "  " << RHS_COLOR_GRAY
              << padRight("#", 4)
              << padRight("тип", kTableKindWidth)
              << padRight("название", kTableTitleWidth)
              << padRight("год", 6)
              << padRight("рейтинг", 9)
              << "прогресс"
              << RHS_COLOR_RESET << std::endl;
    printSeparator('-');

    std::size_t listPosition = 0;
    for (const Movie& movie : movies) {
        ++listPosition;

        std::ostringstream ratingText;
        ratingText << std::fixed << std::setprecision(1) << movie.rating;

        std::cout << "  " << RHS_COLOR_GRAY << padRight(std::to_string(listPosition), 4) << RHS_COLOR_RESET
                  << RHS_COLOR_BRIGHT_RED
                  << padRight(movie.isSeries ? "сериал" : "фильм", kTableKindWidth) << RHS_COLOR_RESET
                  << RHS_COLOR_WHITE << fitWidth(movie.title, kTableTitleWidth) << RHS_COLOR_RESET
                  << RHS_COLOR_GRAY << padRight(std::to_string(movie.releaseYear), 6) << RHS_COLOR_RESET
                  << RHS_COLOR_YELLOW << padRight(ratingText.str(), 9) << RHS_COLOR_RESET;

        const std::optional<WatchProgress> savedProgress = Storage::instance().findWatchProgress(movie.id);
        if (savedProgress.has_value() && savedProgress->lastPositionSec > 0) {
            std::cout << makeCompactProgressText(savedProgress->lastPositionSec, movie.durationSec);
        } else {
            std::cout << RHS_COLOR_GRAY << "—";
        }
        std::cout << RHS_COLOR_RESET << std::endl;
    }
}

// ---------------------------------------------------------------------------
//  Безопасный ввод
// ---------------------------------------------------------------------------
int readInt(int minValue, int maxValue, int fallbackValue) {
    int enteredValue = 0;
    if (!(std::cin >> enteredValue)) {
        // Введены буквы или пустая строка: сбрасываем состояние потока,
        // выбрасываем мусор из буфера и возвращаем значение по умолчанию,
        // чтобы меню не "зависало" на некорректном вводе.
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        if (std::cin.eof()) {
            gInputStreamClosed = true;
        }
        return fallbackValue;
    }
    // Дочитываем остаток строки, чтобы следующий std::getline не получил пустоту.
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    if (std::cin.eof()) {
        gInputStreamClosed = true;
    }
    if (enteredValue < minValue || enteredValue > maxValue) {
        return fallbackValue;
    }
    return enteredValue;
}

std::string readLine(const std::string& prompt) {
    if (!prompt.empty()) {
        std::cout << prompt << std::flush;
    }
    if (std::cin.fail() && !std::cin.eof()) {
        std::cin.clear();
    }
    std::string enteredLine;
    if (!std::getline(std::cin, enteredLine)) {
        gInputStreamClosed = true;
        return std::string();
    }
    return trimText(enteredLine);
}

bool isInputClosed() {
    return gInputStreamClosed || std::cin.eof();
}

namespace {

// Посимвольный ввод со звёздочками: пароль не появляется на экране.
// Windows читает через _getch(), POSIX — через getchar() в неканоническом режиме.
std::string readMaskedCharacters() {
    std::string enteredPassword;
    while (true) {
#ifdef _WIN32
        const int keyCode = _getch();
#else
        const int keyCode = std::getchar();
#endif
        if (keyCode == EOF) {
            gInputStreamClosed = true;
            break;
        }
        if (keyCode == '\r' || keyCode == '\n') {
            break;
        }
        if (keyCode == 8 || keyCode == 127) {          // Backspace
            if (!enteredPassword.empty()) {
                enteredPassword.erase(enteredPassword.size() - 1);
                std::cout << "\b \b" << std::flush;
            }
            continue;
        }
        if (keyCode < 32 || keyCode > 126) {
            // Русские буквы и функциональные клавиши в пароле не поддерживаются:
            // _getch() отдаёт для них коды, которые нельзя однозначно превратить в UTF-8.
            continue;
        }
        enteredPassword.push_back(static_cast<char>(keyCode));
        std::cout << '*' << std::flush;
    }
    std::cout << std::endl;
    return enteredPassword;
}

} // anonymous namespace

// Ввод пароля: символы заменяются звёздочками.
// Если ввод перенаправлен из файла (автотесты, пакетный запуск),
// пароль читается обычной строкой — маскировать нечего.
std::string readPassword(const std::string& prompt) {
    if (!prompt.empty()) {
        std::cout << prompt << std::flush;
    }
    if (isInputClosed()) {
        return std::string();
    }

#ifdef _WIN32
    DWORD consoleMode = 0;
    if (GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &consoleMode) == 0) {
        return readLine(std::string());                // stdin — файл или канал
    }
    return readMaskedCharacters();
#else
    if (!isatty(STDIN_FILENO)) {
        return readLine(std::string());                // stdin — файл или канал
    }
    termios originalSettings{};
    if (tcgetattr(STDIN_FILENO, &originalSettings) != 0) {
        return readLine(std::string());
    }
    termios maskedSettings = originalSettings;
    maskedSettings.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
    maskedSettings.c_cc[VMIN] = 1;
    maskedSettings.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &maskedSettings);

    const std::string enteredPassword = readMaskedCharacters();

    tcsetattr(STDIN_FILENO, TCSANOW, &originalSettings);
    if (std::cin.eof()) {
        gInputStreamClosed = true;
    }
    return enteredPassword;
#endif
}

void waitForEnter() {
    if (isInputClosed()) {
        return;
    }
    std::cout << RHS_COLOR_GRAY << "\n  Нажмите Enter, чтобы продолжить..." << RHS_COLOR_RESET << std::flush;
    (void)readLine("");
}

std::string trimText(const std::string& text) {
    std::size_t firstIndex = 0;
    while (firstIndex < text.size() && std::isspace(static_cast<unsigned char>(text[firstIndex])) != 0) {
        ++firstIndex;
    }
    std::size_t lastIndex = text.size();
    while (lastIndex > firstIndex && std::isspace(static_cast<unsigned char>(text[lastIndex - 1])) != 0) {
        --lastIndex;
    }
    return text.substr(firstIndex, lastIndex - firstIndex);
}

std::string toLowerCase(const std::string& text) {
    std::string loweredText = text;
    std::size_t index = 0;
    while (index < loweredText.size()) {
        const unsigned char firstByte = static_cast<unsigned char>(loweredText[index]);
        if (firstByte < 0x80) {
            loweredText[index] = static_cast<char>(std::tolower(firstByte));
            ++index;
            continue;
        }
        if (index + 1 < loweredText.size()) {
            const unsigned char secondByte = static_cast<unsigned char>(loweredText[index + 1]);
            // Кириллица в UTF-8: "А-П" = D0 90..9F, "Р-Я" = D0 A0..AF, "Ё" = D0 81.
            if (firstByte == 0xD0 && secondByte >= 0x90 && secondByte <= 0x9F) {
                loweredText[index + 1] = static_cast<char>(secondByte + 0x20);   // А -> а
            } else if (firstByte == 0xD0 && secondByte >= 0xA0 && secondByte <= 0xAF) {
                loweredText[index] = static_cast<char>(0xD1);                    // Р -> р
                loweredText[index + 1] = static_cast<char>(secondByte - 0x20);
            } else if (firstByte == 0xD0 && secondByte == 0x81) {
                loweredText[index] = static_cast<char>(0xD1);                    // Ё -> ё
                loweredText[index + 1] = static_cast<char>(0x91);
            }
            index += 2;
            continue;
        }
        ++index;
    }
    return loweredText;
}

bool consoleKeyPressed() {
#ifdef _WIN32
    return _kbhit() != 0;
#else
    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(STDIN_FILENO, &readSet);
    timeval zeroTimeout{};
    zeroTimeout.tv_sec = 0;
    zeroTimeout.tv_usec = 0;
    return select(STDIN_FILENO + 1, &readSet, nullptr, nullptr, &zeroTimeout) > 0;
#endif
}

int readConsoleKey() {
    int keyCode = 0;
#ifdef _WIN32
    keyCode = _getch();
#else
    termios originalSettings{};
    if (tcgetattr(STDIN_FILENO, &originalSettings) == 0) {
        termios rawSettings = originalSettings;
        rawSettings.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO));
        rawSettings.c_cc[VMIN] = 1;
        rawSettings.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &rawSettings);
        keyCode = std::getchar();
        tcsetattr(STDIN_FILENO, TCSANOW, &originalSettings);
    } else {
        keyCode = std::getchar();
    }
#endif
    if (keyCode == EOF) {
        gInputStreamClosed = true;
    }
    return keyCode;
}

void sleepMilliseconds(int milliseconds) {
    if (milliseconds <= 0) {
        return;
    }
#ifdef _WIN32
    Sleep(static_cast<DWORD>(milliseconds));
#else
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
#endif
}

// ---------------------------------------------------------------------------
//  Даты и время
// ---------------------------------------------------------------------------
std::string formatDuration(int totalSeconds) {
    const int safeSeconds = totalSeconds > 0 ? totalSeconds : 0;
    const int hours = safeSeconds / kSecondsInHour;
    const int minutes = (safeSeconds % kSecondsInHour) / kSecondsInMinute;
    const int seconds = safeSeconds % kSecondsInMinute;

    std::ostringstream text;
    if (hours > 0) {
        text << hours << " ч " << std::setw(2) << std::setfill('0') << minutes << " мин";
    } else if (minutes > 0) {
        text << minutes << " мин " << std::setw(2) << std::setfill('0') << seconds << " с";
    } else {
        text << seconds << " с";
    }
    return text.str();
}

std::string currentTimestamp() {
    const std::string formattedTime = formatTimeValue(std::time(nullptr), "%Y-%m-%d %H:%M:%S");
    return formattedTime.empty() ? std::string("1970-01-01 00:00:00") : formattedTime;
}

std::string currentDateText() {
    const std::string formattedDate = formatTimeValue(std::time(nullptr), "%Y-%m-%d");
    return formattedDate.empty() ? std::string("1970-01-01") : formattedDate;
}

std::string dateAfterDaysFromToday(int daysToAdd) {
    const std::time_t futureTime = std::time(nullptr) + static_cast<std::time_t>(daysToAdd) * kSecondsInDay;
    const std::string formattedDate = formatTimeValue(futureTime, "%Y-%m-%d");
    return formattedDate.empty() ? currentDateText() : formattedDate;
}

std::string addDaysToDateText(const std::string& dateText, int daysToAdd) {
    std::time_t baseTime = 0;
    if (!dateTextToTime(dateText, baseTime)) {
        return dateAfterDaysFromToday(daysToAdd);
    }
    const std::time_t shiftedTime = baseTime + static_cast<std::time_t>(daysToAdd) * kSecondsInDay;
    const std::string formattedDate = formatTimeValue(shiftedTime, "%Y-%m-%d");
    return formattedDate.empty() ? currentDateText() : formattedDate;
}

bool isDateNotExpired(const std::string& dateText) {
    std::time_t validUntilTime = 0;
    if (!dateTextToTime(dateText, validUntilTime)) {
        return false;
    }
    std::time_t todayTime = 0;
    if (!todayNoonTime(todayTime)) {
        return false;
    }
    // Подписка действует включительно до указанной даты.
    return validUntilTime >= todayTime;
}

int daysRemainingUntil(const std::string& dateText) {
    std::time_t validUntilTime = 0;
    if (!dateTextToTime(dateText, validUntilTime)) {
        return 0;
    }
    std::time_t todayTime = 0;
    if (!todayNoonTime(todayTime)) {
        return 0;
    }
    const long long differenceSeconds = static_cast<long long>(validUntilTime) - static_cast<long long>(todayTime);
    if (differenceSeconds <= 0) {
        return 0;
    }
    return static_cast<int>((differenceSeconds + kSecondsInDay / 2) / kSecondsInDay);
}

bool openUrlInBrowser(const std::string& url) {
    if (url.empty()) {
        return false;
    }
#ifdef _WIN32
    const HINSTANCE launchResult = ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<std::intptr_t>(launchResult) > 32;
#else
    // На других платформах ссылку просто показываем в консоли.
    (void)url;
    return false;
#endif
}

} // namespace redhead
