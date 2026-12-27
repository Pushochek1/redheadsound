// ===========================================================================
//  RedHeadSound — локальный консольный онлайн-кинотеатр (C++17, MSVC 2022)
//  Файл: Admin.cpp — МОДУЛЬ 5 «Панель администратора»
//
//  Соответствует диаграммам проекта:
//    UseCase:  «Добавить фильм/сериал», «Изменить/удалить фильм/сериал»
//    StateChart: «Вход в панель админа» -> «Нажатие кнопки "добавить"» ->
//                «Добавляет фильм/сериал (описание/трейлер)» -> «Сохранение» ->
//                «Фильм/сериал добавлен в каталог» -> «Админ добавил фильм»
//    IDEF0: «Каталог (описание, трейлер и добавление фильмов)»
//
//  Изменения каталога пишутся в catalog.tsv (атомарно, как и userdata.tsv).
//  Исключения в этом модуле НЕ используются: Storage::addMovie / updateMovie /
//  deleteMovie возвращают bool + текст ошибки, поэтому блоков try/catch в
//  проекте остаётся ровно три — как требует задание преподавателя.
// ===========================================================================

#include "Core.h"

#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace redhead {
namespace {

// ---------------------------------------------------------------------------
//  Именованные константы модуля
// ---------------------------------------------------------------------------
constexpr const char* kAdminLogin = "admin";        // логин администратора
constexpr const char* kAdminPassword = "admin123";  // пароль администратора

constexpr int kMenuAdd = 1;
constexpr int kMenuEdit = 2;
constexpr int kMenuDelete = 3;
constexpr int kMenuShowCatalog = 4;
constexpr int kMenuBack = 0;
constexpr int kInvalidChoice = -1;

constexpr int kKindFilm = 1;
constexpr int kKindSeries = 2;

constexpr int kMinimumYear = 1900;
constexpr int kMaximumYear = 2100;
constexpr int kMinimumFilmMinutes = 1;
constexpr int kMaximumFilmMinutes = 600;
constexpr int kMinimumEpisodeMinutes = 5;
constexpr int kMaximumEpisodeMinutes = 300;
constexpr int kMinimumEpisodeCount = 1;
constexpr int kMaximumEpisodeCount = 1000;
constexpr double kMinimumRating = 0.0;
constexpr double kMaximumRating = 10.0;

constexpr int kDefaultFilmMinutes = 120;
constexpr int kDefaultEpisodeMinutes = 45;
constexpr int kDefaultEpisodeCount = 1;

constexpr std::size_t kMaximumTitleLength = 80;
constexpr std::size_t kMaximumGenreLength = 60;
constexpr std::size_t kMaximumDescriptionLength = 400;
constexpr std::size_t kMaximumUrlLength = 200;

constexpr int kConfirmYes = 1;
constexpr int kConfirmNo = 0;
constexpr int kSaveSimulationMilliseconds = 300;

// ---------------------------------------------------------------------------
//  Вспомогательные запросы полей формы.
//  Пустой ввод = оставить текущее значение (оно показано в квадратных скобках).
//  Возвращают false, если ввод некорректен или поток ввода закрыт.
// ---------------------------------------------------------------------------
bool askTextField(const std::string& prompt, std::string& targetValue, std::size_t maximumLength,
                  const std::string& emptyHint = std::string()) {
    const std::string shownValue = targetValue.empty() ? emptyHint : targetValue;
    const std::string promptText = shownValue.empty()
                                       ? prompt + ": "
                                       : prompt + " [" + shownValue + "]: ";
    const std::string enteredValue = readLine(promptText);
    if (isInputClosed()) {
        return false;
    }
    if (enteredValue.empty()) {
        return true;   // оставляем прежнее значение
    }
    if (enteredValue.size() > maximumLength) {
        std::cout << "  " << RHS_COLOR_RED << "Слишком длинное значение (максимум "
                  << maximumLength << " символов)." << RHS_COLOR_RESET << std::endl;
        return false;
    }
    targetValue = enteredValue;
    return true;
}

bool askIntegerField(const std::string& prompt, int& targetValue, int minimumValue, int maximumValue) {
    const std::string promptText = prompt + " (" + std::to_string(minimumValue) + "—"
                                 + std::to_string(maximumValue) + ") [" + std::to_string(targetValue) + "]: ";
    const std::string enteredValue = readLine(promptText);
    if (isInputClosed()) {
        return false;
    }
    if (enteredValue.empty()) {
        return true;
    }
    const int parsedValue = parseIntegerText(enteredValue, kInvalidChoice);
    if (parsedValue < minimumValue || parsedValue > maximumValue) {
        std::cout << "  " << RHS_COLOR_RED << "Нужно целое число от " << minimumValue
                  << " до " << maximumValue << "." << RHS_COLOR_RESET << std::endl;
        return false;
    }
    targetValue = parsedValue;
    return true;
}

bool askDecimalField(const std::string& prompt, double& targetValue, double minimumValue, double maximumValue) {
    std::ostringstream shownValue;
    shownValue << std::fixed << std::setprecision(1) << targetValue;
    const std::string enteredValue = readLine(prompt + " (" + std::to_string(static_cast<int>(minimumValue))
                                              + "—" + std::to_string(static_cast<int>(maximumValue)) + ") ["
                                              + shownValue.str() + "]: ");
    if (isInputClosed()) {
        return false;
    }
    if (enteredValue.empty()) {
        return true;
    }
    const double parsedValue = parseDecimalText(enteredValue, -1.0);
    if (parsedValue < minimumValue || parsedValue > maximumValue) {
        std::cout << "  " << RHS_COLOR_RED << "Нужно число от " << minimumValue
                  << " до " << maximumValue << " (например, 8.5)." << RHS_COLOR_RESET << std::endl;
        return false;
    }
    targetValue = parsedValue;
    return true;
}

int currentYearValue() {
    const std::string dateText = currentDateText();   // формат "ГГГГ-ММ-ДД"
    const int yearValue = parseIntegerText(dateText.substr(0, 4), kMinimumYear);
    return yearValue < kMinimumYear ? kMinimumYear : yearValue;
}

// ---------------------------------------------------------------------------
//  Вход в панель администратора (состояние «Вход в панель админа»)
// ---------------------------------------------------------------------------
bool authenticateAdmin() {
    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "ВХОД В ПАНЕЛЬ АДМИНИСТРАТОРА"
              << RHS_COLOR_RESET << std::endl;
    printSeparator('-');
    std::cout << "  " << RHS_COLOR_GRAY << "Доступ по умолчанию: логин «" << kAdminLogin
              << "», пароль «" << kAdminPassword << "»" << RHS_COLOR_RESET << std::endl;

    const std::string enteredLogin = readLine("\n  Логин администратора (Enter — отмена): ");
    if (isInputClosed() || enteredLogin.empty()) {
        return false;
    }
    const std::string enteredPassword = readLine("  Пароль: ");
    if (isInputClosed()) {
        return false;
    }

    if (enteredLogin == kAdminLogin && enteredPassword == kAdminPassword) {
        std::cout << "  " << RHS_COLOR_GREEN << "Доступ разрешён." << RHS_COLOR_RESET << std::endl;
        return true;
    }

    std::cout << "  " << RHS_COLOR_RED << "Ошибка входа: неверный логин или пароль."
              << RHS_COLOR_RESET << std::endl;
    waitForEnter();
    return false;
}

// ---------------------------------------------------------------------------
//  Форма фильма/сериала: описание и трейлер заполняются здесь же
//  (состояние «Добавляет фильм/сериал (описание/трейлер)»)
// ---------------------------------------------------------------------------
std::optional<Movie> readMovieForm(const Movie& baseMovie) {
    Movie workingMovie = baseMovie;

    printSeparator('-');
    std::cout << "  " << RHS_COLOR_GRAY
              << "Пустой ввод оставляет значение в квадратных скобках."
              << RHS_COLOR_RESET << std::endl;

    if (!askTextField("  Название", workingMovie.title, kMaximumTitleLength)) {
        return std::nullopt;
    }
    if (workingMovie.title.empty()) {
        std::cout << "  " << RHS_COLOR_RED << "Название не может быть пустым."
                  << RHS_COLOR_RESET << std::endl;
        return std::nullopt;
    }

    int kindChoice = workingMovie.isSeries ? kKindSeries : kKindFilm;
    if (!askIntegerField("  Тип: 1 — фильм, 2 — сериал", kindChoice, kKindFilm, kKindSeries)) {
        return std::nullopt;
    }
    workingMovie.isSeries = (kindChoice == kKindSeries);

    if (!askIntegerField("  Год выхода", workingMovie.releaseYear, kMinimumYear, kMaximumYear)) {
        return std::nullopt;
    }
    if (!askTextField("  Жанр", workingMovie.genre, kMaximumGenreLength)) {
        return std::nullopt;
    }
    if (workingMovie.genre.empty()) {
        workingMovie.genre = "без жанра";
    }

    if (workingMovie.isSeries) {
        if (workingMovie.episodeCount <= 0) {
            workingMovie.episodeCount = kDefaultEpisodeCount;
        }
        if (!askIntegerField("  Количество серий", workingMovie.episodeCount,
                             kMinimumEpisodeCount, kMaximumEpisodeCount)) {
            return std::nullopt;
        }
        int episodeMinutes = workingMovie.durationSec > 0
                                 ? workingMovie.durationSec / kSecondsInMinute
                                 : kDefaultEpisodeMinutes;
        if (!askIntegerField("  Длительность одной серии, минут", episodeMinutes,
                             kMinimumEpisodeMinutes, kMaximumEpisodeMinutes)) {
            return std::nullopt;
        }
        workingMovie.durationSec = episodeMinutes * kSecondsInMinute;
    } else {
        workingMovie.episodeCount = 0;
        int filmMinutes = workingMovie.durationSec > 0
                              ? workingMovie.durationSec / kSecondsInMinute
                              : kDefaultFilmMinutes;
        if (!askIntegerField("  Длительность, минут", filmMinutes,
                             kMinimumFilmMinutes, kMaximumFilmMinutes)) {
            return std::nullopt;
        }
        workingMovie.durationSec = filmMinutes * kSecondsInMinute;
    }

    if (!askDecimalField("  Рейтинг", workingMovie.rating, kMinimumRating, kMaximumRating)) {
        return std::nullopt;
    }
    if (!askTextField("  Описание", workingMovie.description, kMaximumDescriptionLength)) {
        return std::nullopt;
    }
    if (!askTextField("  Ссылка на трейлер (пусто — сгенерировать автоматически)",
                      workingMovie.trailerUrl, kMaximumUrlLength, "сгенерировать")) {
        return std::nullopt;
    }
    if (workingMovie.trailerUrl.empty()) {
        workingMovie.trailerUrl = makeTrailerUrl(workingMovie.id);
    }
    workingMovie.streamUrl = makeStreamUrl(workingMovie.isSeries, workingMovie.id);
    return workingMovie;
}

// Выбор фильма из каталога по номеру строки (0 — отмена).
std::optional<Movie> selectMovieFromCatalog() {
    const std::vector<Movie> catalogMovies = Storage::instance().getMovieCatalog();
    if (catalogMovies.empty()) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Каталог пуст." << RHS_COLOR_RESET << std::endl;
        return std::nullopt;
    }
    printMovieTable(catalogMovies);
    std::cout << "\n  Введите номер строки (1—" << catalogMovies.size() << "), 0 — отмена: ";

    const int enteredPosition = readInt(0, static_cast<int>(catalogMovies.size()), kInvalidChoice);
    if (isInputClosed() || enteredPosition <= 0) {
        return std::nullopt;
    }
    if (enteredPosition > static_cast<int>(catalogMovies.size())) {
        std::cout << "  " << RHS_COLOR_RED << "Нет такой строки в каталоге."
                  << RHS_COLOR_RESET << std::endl;
        return std::nullopt;
    }
    return catalogMovies[static_cast<std::size_t>(enteredPosition) - 1];
}

// ---------------------------------------------------------------------------
//  Добавление фильма/сериала
// ---------------------------------------------------------------------------
void runAddMovieScreen() {
    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "ДОБАВЛЕНИЕ ФИЛЬМА/СЕРИАЛА"
              << RHS_COLOR_RESET << std::endl;

    Movie newMovie;
    newMovie.id = Storage::instance().makeNextMovieId();   // id выдаётся заранее: он нужен для ссылок
    newMovie.releaseYear = currentYearValue();
    newMovie.rating = 0.0;

    const std::optional<Movie> filledMovie = readMovieForm(newMovie);
    if (!filledMovie.has_value()) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Добавление отменено." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    printSeparator('-');
    std::cout << "  " << RHS_COLOR_GRAY << "Предпросмотр карточки:" << RHS_COLOR_RESET << std::endl;
    printMovieCard(filledMovie.value());

    std::cout << "  Сохранить в каталог? [" << kConfirmYes << " — да, " << kConfirmNo << " — нет]: ";
    if (readInt(kConfirmNo, kConfirmYes, kConfirmNo) != kConfirmYes) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Добавление отменено." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    std::cout << "  " << RHS_COLOR_GRAY << "Сохранение" << std::flush;
    sleepMilliseconds(kSaveSimulationMilliseconds);
    std::cout << "..." << RHS_COLOR_RESET << std::endl;

    std::string errorMessage;
    if (Storage::instance().addMovie(filledMovie.value(), errorMessage)) {
        std::cout << "  " << RHS_COLOR_GREEN << "Фильм/сериал добавлен в каталог: «"
                  << filledMovie->title << "» (id " << filledMovie->id << ")"
                  << RHS_COLOR_RESET << std::endl;
        std::cout << "  " << RHS_COLOR_GREEN << "Админ добавил фильм." << RHS_COLOR_RESET << std::endl;
        std::cout << "  " << RHS_COLOR_GRAY << "Каталог сохранён в " << kCatalogFileName
                  << RHS_COLOR_RESET << std::endl;
    } else {
        std::cout << "  " << RHS_COLOR_RED << "Не удалось сохранить каталог: " << errorMessage
                  << RHS_COLOR_RESET << std::endl;
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Изменение фильма/сериала (UseCase «Изменить/удалить фильм/сериал»)
// ---------------------------------------------------------------------------
void runEditMovieScreen() {
    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "ИЗМЕНЕНИЕ ФИЛЬМА/СЕРИАЛА"
              << RHS_COLOR_RESET << std::endl;

    const std::optional<Movie> selectedMovie = selectMovieFromCatalog();
    if (!selectedMovie.has_value()) {
        waitForEnter();
        return;
    }

    std::cout << "\n  " << RHS_COLOR_GRAY << "Редактируется: «" << selectedMovie->title
              << "» (id " << selectedMovie->id << ")" << RHS_COLOR_RESET << std::endl;

    const std::optional<Movie> editedMovie = readMovieForm(selectedMovie.value());
    if (!editedMovie.has_value()) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Изменение отменено." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    printSeparator('-');
    std::cout << "  " << RHS_COLOR_GRAY << "Предпросмотр карточки:" << RHS_COLOR_RESET << std::endl;
    printMovieCard(editedMovie.value());

    std::cout << "  Применить изменения? [" << kConfirmYes << " — да, " << kConfirmNo << " — нет]: ";
    if (readInt(kConfirmNo, kConfirmYes, kConfirmNo) != kConfirmYes) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Изменение отменено." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    std::string errorMessage;
    if (Storage::instance().updateMovie(editedMovie.value(), errorMessage)) {
        std::cout << "  " << RHS_COLOR_GREEN << "Карточка обновлена: «" << editedMovie->title
                  << "»" << RHS_COLOR_RESET << std::endl;
        std::cout << "  " << RHS_COLOR_GRAY << "Каталог сохранён в " << kCatalogFileName
                  << RHS_COLOR_RESET << std::endl;
    } else {
        std::cout << "  " << RHS_COLOR_RED << "Не удалось сохранить каталог: " << errorMessage
                  << RHS_COLOR_RESET << std::endl;
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Удаление фильма/сериала
// ---------------------------------------------------------------------------
void runDeleteMovieScreen() {
    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "УДАЛЕНИЕ ФИЛЬМА/СЕРИАЛА"
              << RHS_COLOR_RESET << std::endl;

    const std::optional<Movie> selectedMovie = selectMovieFromCatalog();
    if (!selectedMovie.has_value()) {
        waitForEnter();
        return;
    }

    std::cout << "\n  Удалить «" << selectedMovie->title << "» (" << selectedMovie->releaseYear
              << ")? [" << kConfirmYes << " — да, " << kConfirmNo << " — нет]: ";
    if (readInt(kConfirmNo, kConfirmYes, kConfirmNo) != kConfirmYes) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Удаление отменено." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    std::string errorMessage;
    if (Storage::instance().deleteMovie(selectedMovie->id, errorMessage)) {
        std::cout << "  " << RHS_COLOR_GREEN << "Фильм/сериал удалён из каталога: «"
                  << selectedMovie->title << "»" << RHS_COLOR_RESET << std::endl;
        std::cout << "  " << RHS_COLOR_GRAY << "Каталог сохранён в " << kCatalogFileName
                  << ", прогресс просмотра удалённого фильма очищен." << RHS_COLOR_RESET << std::endl;
    } else {
        std::cout << "  " << RHS_COLOR_RED << "Удалить не удалось: " << errorMessage
                  << RHS_COLOR_RESET << std::endl;
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Просмотр каталога глазами администратора
// ---------------------------------------------------------------------------
void runAdminCatalogScreen() {
    const std::vector<Movie> catalogMovies = Storage::instance().getMovieCatalog();

    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "КАТАЛОГ"
              << RHS_COLOR_RESET << "  " << RHS_COLOR_GRAY << "| всего позиций: "
              << catalogMovies.size() << " · файл " << kCatalogFileName << RHS_COLOR_RESET << std::endl;
    printSeparator('-');
    printMovieTable(catalogMovies);
    printSeparator('-');
    waitForEnter();
}

} // anonymous namespace

// ===========================================================================
//  Точка входа модуля «Панель администратора»
// ===========================================================================
void runAdminModule() {
    if (!authenticateAdmin()) {
        return;   // «Ошибка входа» — возврат в главное меню
    }

    while (true) {
        const std::size_t movieCount = Storage::instance().getMovieCatalog().size();

        printAppHeader();
        std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "ПАНЕЛЬ АДМИНИСТРАТОРА"
                  << RHS_COLOR_RESET << std::endl;
        std::cout << "  " << RHS_COLOR_GRAY << "Фильмов и сериалов в каталоге: " << movieCount
                  << " · изменения пишутся в " << kCatalogFileName << RHS_COLOR_RESET << std::endl;
        printSeparator('-');
        std::cout << "   " << kMenuAdd << " — Добавить фильм/сериал" << std::endl;
        std::cout << "   " << kMenuEdit << " — Изменить фильм/сериал" << std::endl;
        std::cout << "   " << kMenuDelete << " — Удалить фильм/сериал" << std::endl;
        std::cout << "   " << kMenuShowCatalog << " — Показать каталог" << std::endl;
        std::cout << "   " << kMenuBack << " — Выйти из панели администратора" << std::endl;
        std::cout << "\n  Ваш выбор: ";

        const int menuChoice = readInt(kMenuBack, kMenuShowCatalog, kInvalidChoice);
        if (isInputClosed()) {
            return;
        }

        switch (menuChoice) {
            case kMenuAdd:
                std::cout << "  " << RHS_COLOR_GRAY << "Нажатие кнопки «добавить»."
                          << RHS_COLOR_RESET << std::endl;
                runAddMovieScreen();
                break;
            case kMenuEdit:
                runEditMovieScreen();
                break;
            case kMenuDelete:
                runDeleteMovieScreen();
                break;
            case kMenuShowCatalog:
                runAdminCatalogScreen();
                break;
            case kMenuBack:
                return;
            default:
                std::cout << "  " << RHS_COLOR_RED << "Нет такого пункта меню."
                          << RHS_COLOR_RESET << std::endl;
                waitForEnter();
                break;
        }
    }
}

} // namespace redhead
