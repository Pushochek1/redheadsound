#pragma once
// ===========================================================================
//  RedHeadSound — локальный консольный онлайн-кинотеатр (C++17, MSVC 2022)
//  Файл: Core.h
//
//  Единый заголовок проекта. Здесь находятся:
//    * цветовая тема ANSI truecolor (макросы RHS_COLOR_*);
//    * модели данных: Movie, User, WatchProgress;
//    * потокобезопасное хранилище Storage (единственный экземпляр — синглтон);
//    * консольные утилиты: безопасный ввод, очистка экрана, работа с датами;
//    * объявления точек входа четырёх модулей приложения.
//
//  Отдельные .h на каждый модуль не создаются намеренно: публичные
//  объявления всех модулей собраны здесь, реализации лежат в .cpp файлах:
//    Account.cpp — личный кабинет;
//    Catalog.cpp — каталог и просмотр фильмов/сериалов;
//    Payment.cpp — оплата подписки;
//    Top250.cpp  — подборка «Топ-250».
// ===========================================================================

#include <cstddef>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
//  Цветовая тема RedHeadSound: чёрный фон + красные акценты.
//  Это ANSI escape-последовательности (truecolor: 38;2;R;G;B для текста и
//  48;2;R;G;B для фона). В Windows 10/11 они начинают работать после
//  включения ENABLE_VIRTUAL_TERMINAL_PROCESSING (см. enableVirtualTerminal()).
// ---------------------------------------------------------------------------
#define RHS_COLOR_RESET        "\x1b[0m"                  // сброс всех атрибутов
#define RHS_COLOR_RED          "\x1b[38;2;214;32;56m"     // основной красный
#define RHS_COLOR_BRIGHT_RED   "\x1b[38;2;255;90;105m"    // яркий красный (акцент)
#define RHS_COLOR_DEEP_RED     "\x1b[38;2;138;16;40m"     // тёмно-красный (рамки)
#define RHS_COLOR_WHITE        "\x1b[38;2;238;238;238m"   // основной текст
#define RHS_COLOR_GRAY         "\x1b[38;2;146;146;152m"   // второстепенный текст
#define RHS_COLOR_GREEN        "\x1b[38;2;96;196;128m"    // успех / активная подписка
#define RHS_COLOR_YELLOW       "\x1b[38;2;232;192;84m"    // предупреждение
#define RHS_COLOR_DARK_BG      "\x1b[48;2;10;10;12m"      // почти чёрный фон
#define RHS_COLOR_PANEL_BG     "\x1b[48;2;26;14;18m"      // фон панели (тёмно-красный)
#define RHS_COLOR_BOLD         "\x1b[1m"                  // жирный шрифт
#define RHS_CLEAR_SCREEN       "\x1b[2J\x1b[H"            // очистка экрана + курсор в начало

namespace redhead {

// ---------------------------------------------------------------------------
//  Именованные константы уровня приложения (вместо "магических чисел")
// ---------------------------------------------------------------------------
constexpr const char* kApplicationName = "RedHeadSound";
constexpr const char* kApplicationTagline = "онлайн-кинотеатр";
constexpr const char* kUserDataFileName = "userdata.tsv";
constexpr const char* kUserDataTemporarySuffix = ".tmp";
constexpr const char* kCatalogFileName = "catalog.tsv";
constexpr int kUserDataFormatVersion = 1;

constexpr int kSecondsInMinute = 60;
constexpr int kSecondsInHour = 3600;
constexpr int kSecondsInDay = 86400;

constexpr int kProgressBarWidth = 40;      // ширина полосы прогресса в символах
constexpr int kMenuWidth = 74;             // ширина разделителей меню в символах
constexpr int kDescriptionWrapWidth = 132; // перенос описания (в байтах UTF-8: буква = 2 байта)
constexpr int kTop250SliceSize = 4;        // размер среза подборки «Топ-250»

// ---------------------------------------------------------------------------
//  Подписка
// ---------------------------------------------------------------------------
enum class SubscriptionPlan {
    None = 0,   // подписки нет
    Month = 1,  // 1 месяц
    Quarter = 2,// 3 месяца
    Year = 3    // 12 месяцев
};

std::string planToText(SubscriptionPlan plan);         // "Month" — для файла userdata.tsv
std::string planToRussianText(SubscriptionPlan plan);  // "1 месяц" — для интерфейса
SubscriptionPlan planFromText(const std::string& text);// разбор значения из файла
int planDurationDays(SubscriptionPlan plan);           // длительность подписки в днях
int planPriceRub(SubscriptionPlan plan);               // цена в рублях

// ---------------------------------------------------------------------------
//  Модели данных
// ---------------------------------------------------------------------------
struct Movie {
    int id = 0;                     // идентификатор фильма в каталоге
    std::string title;              // название
    bool isSeries = false;          // true = сериал, false = фильм
    int releaseYear = 0;            // год выхода
    std::string genre;              // жанр
    int durationSec = 0;            // длительность: фильма или одной серии, в секундах
    int episodeCount = 0;           // количество серий (0 для фильма)
    double rating = 0.0;            // рейтинг по десятибалльной шкале
    int topRank = 0;                // место в «Топ-250» (0 = не входит в подборку)
    std::string description;        // краткое описание
    std::string trailerUrl;         // ссылка на трейлер
    std::string streamUrl;          // ссылка на поток (потоковое вещание)
};

struct User {
    std::string login;                      // логин (только латиница, цифры, _ - .)
    std::string displayName;                // отображаемое имя (можно по-русски)
    SubscriptionPlan plan = SubscriptionPlan::None; // текущий тариф
    std::string subscriptionValidUntil;     // дата окончания подписки, формат "ГГГГ-ММ-ДД"
    bool isLoggedIn = false;                // выполнен ли вход
};

struct WatchProgress {
    int movieId = 0;                // идентификатор фильма
    int lastPositionSec = 0;        // позиция просмотра в секундах от начала
    std::string updatedAt;          // когда обновлено, формат "ГГГГ-ММ-ДД ЧЧ:ММ:СС"
};

// ---------------------------------------------------------------------------
//  Storage — потокобезопасное хранилище (синглтон).
//
//  ВАЖНО ДЛЯ ЗАДАНИЯ ПРЕПОДАВАТЕЛЯ:
//  именно методы этого класса выбрасывают исключения (throw) в Core.cpp:
//    Storage::saveUserProfile(...)   -> throw std::invalid_argument / std::runtime_error
//    Storage::saveWatchProgress(...) -> throw std::invalid_argument / std::runtime_error
//    Storage::flushToDisk()          -> throw std::runtime_error
//  Их ловят три блока catch в файлах AccountCatch.inc, CatalogCatch.inc,
//  PaymentCatch.inc.
//
//  Все публичные методы защищены std::mutex: приложение локальное, но
//  сохранение вызывается и из обработчика консольных сигналов (отдельный
//  поток), поэтому гонки данных недопустимы.
// ---------------------------------------------------------------------------
class Storage {
public:
    static Storage& instance();

    Storage(const Storage&) = delete;
    Storage& operator=(const Storage&) = delete;

    // Чтение файла userdata.tsv при старте (не бросает исключений: битые
    // строки просто пропускаются, отсутствующий файл = чистый профиль).
    void loadFromDisk();

    // ---- Профиль пользователя -------------------------------------------------
    User getUserProfile() const;                     // копия профиля
    void saveUserProfile(const User& userProfile);   // память + диск, МОЖЕТ БРОСИТЬ исключение
    bool hasActiveSubscription() const;              // активна ли подписка на сегодня

    // ---- Каталог --------------------------------------------------------------
    std::vector<Movie> getMovieCatalog() const;              // копия каталога
    std::optional<Movie> findMovie(int movieId) const;       // поиск по id
    std::vector<Movie> getTop250Slice() const;               // срез подборки «Топ-250»

    // ---- Прогресс просмотра ---------------------------------------------------
    std::optional<WatchProgress> findWatchProgress(int movieId) const;
    std::vector<WatchProgress> getWatchHistory() const;
    void saveWatchProgress(const WatchProgress& progress);   // МОЖЕТ БРОСИТЬ исключение
    int getTotalWatchedSeconds() const;                      // суммарное время просмотра

    // ---- Панель администратора: изменение каталога -----------------------------
    // Внимание: эти методы НЕ бросают исключений (они возвращают false и текст
    // ошибки), чтобы количество блоков try/catch в проекте осталось ровно три —
    // как требует задание преподавателя.
    bool addMovie(const Movie& movie, std::string& errorMessage);
    bool updateMovie(const Movie& movie, std::string& errorMessage);
    bool deleteMovie(int movieId, std::string& errorMessage);
    int makeNextMovieId() const;                 // следующий свободный id каталога

    // ---- Запись на диск -------------------------------------------------------
    void flushToDisk();              // атомарная запись, МОЖЕТ БРОСИТЬ исключение
    void flushToDiskNoThrow() noexcept; // то же самое, но без исключений: для обработчика сигналов и выхода

private:
    Storage();

    void buildDemoCatalog();

    // --- внутренние помощники каталога (вызываются под взятым мьютексом) ---
    void loadCatalogFromDiskLocked();
    bool saveCatalogLocked(std::string& errorMessage) const;
    std::string serializeCatalogLocked() const;
    int makeNextMovieIdLocked() const;

    // Вспомогательные методы, которые вызываются только под уже взятым мьютексом
    const Movie* findMovieLocked(int movieId) const;
    std::optional<WatchProgress> findWatchProgressLocked(int movieId) const;
    std::string serializeUserDataLocked() const;
    void writeUserDataFileLocked() const;              // бросает std::runtime_error
    void writeUserDataFileNoThrowLocked() const noexcept;

    mutable std::mutex dataMutex;             // защищает все поля ниже
    std::vector<Movie> movieCatalog;          // наполняется в buildDemoCatalog()
    User currentUser;                         // профиль текущего пользователя
    std::vector<WatchProgress> watchProgressList; // прогресс по фильмам
};

// ---------------------------------------------------------------------------
//  Консольные утилиты (реализация в Core.cpp)
// ---------------------------------------------------------------------------
void enableVirtualTerminal();          // ANSI + UTF-8 в консоли Windows
void clearScreen();                    // очистка экрана с сохранением темы
void printSeparator(char symbol = '-', int length = kMenuWidth);
void printAppHeader();                 // шапка приложения
void printUserStatusLine(const User& userProfile);   // строка "гость / логин, подписка"
void printMovieCard(const Movie& movie);             // карточка фильма целиком
void printMovieTable(const std::vector<Movie>& movies); // таблица каталога
std::string makeProgressBarText(int currentPositionSec, int totalPositionSec);
void printProgressBar(int currentPositionSec, int totalPositionSec);

int readInt(int minValue, int maxValue, int fallbackValue); // безопасный ввод числа
std::string readLine(const std::string& prompt);
bool isInputClosed();                  // входной поток закончился (Ctrl+Z / конец файла)
void waitForEnter();                   // пауза "нажмите Enter"
std::string trimText(const std::string& text);
int parseIntegerText(const std::string& text, int fallbackValue);   // разбор без исключений
double parseDecimalText(const std::string& text, double fallbackValue);
std::string makeTrailerUrl(int movieId);                            // ссылка на трейлер по id
std::string makeStreamUrl(bool isSeries, int movieId);              // ссылка на поток по id
std::string toLowerCase(const std::string& text); // корректно понижает регистр и для кириллицы

bool consoleKeyPressed();              // нажата ли клавиша (без блокировки)
int readConsoleKey();                  // прочитать код нажатой клавиши
void sleepMilliseconds(int milliseconds);

std::string formatDuration(int totalSeconds);   // 8520 -> "2 ч 22 мин"
std::string currentTimestamp();                 // "2026-12-27 21:15:04"
std::string currentDateText();                  // "2026-12-27"
std::string dateAfterDaysFromToday(int daysToAdd);
std::string addDaysToDateText(const std::string& dateText, int daysToAdd);
bool isDateNotExpired(const std::string& dateText); // дата ещё не прошла?
int daysRemainingUntil(const std::string& dateText); // сколько дней осталось

std::string movieKindLabel(const Movie& movie);  // "[фильм]" / "[сериал]"
bool openUrlInBrowser(const std::string& url);   // открыть ссылку в браузере

// ---------------------------------------------------------------------------
//  Точки входа модулей
// ---------------------------------------------------------------------------
void runAccountModule();   // Account.cpp — личный кабинет
void runCatalogModule();   // Catalog.cpp — каталог
void runPaymentModule();   // Payment.cpp — оплата подписки
void runTop250Module();    // Top250.cpp  — подборка «Топ-250»
void runAdminModule();     // Admin.cpp   — панель администратора (каталог)

// Общая функция модулей каталога и «Топ-250»: экран фильма с просмотром.
// Реализована в Catalog.cpp, поэтому пункт «9 — тест ошибки» доступен
// и из подборки «Топ-250».
bool openMovieScreen(int movieId);

} // namespace redhead
