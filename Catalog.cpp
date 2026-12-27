// ===========================================================================
//  RedHeadSound — локальный консольный онлайн-кинотеатр (C++17, MSVC 2022)
//  Файл: Catalog.cpp — МОДУЛЬ 2 «Выбор фильма/сериала» + экран просмотра
//
//  Здесь находится СВЯЗКА №2 задания преподавателя:
//    try   -> функция saveWatchProgressSafely() в этом файле (Catalog.cpp);
//    throw -> Storage::saveWatchProgress() в файле Core.cpp (позиция < 0);
//    catch -> файл CatalogCatch.inc, подключённый через #include внутри функции.
//    Проверка: пункт «9 — тест ошибки» на экране фильма записывает позицию -1.
// ===========================================================================

#include "Core.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace redhead {
namespace {

// ---------------------------------------------------------------------------
//  Именованные константы модуля
// ---------------------------------------------------------------------------
constexpr int kPlaybackTickCount = 8;            // тиков симуляции за один "пуск"
constexpr int kPlaybackTickMilliseconds = 250;   // длительность тика, мс
constexpr int kPlaybackStepSec = 60;             // сколько секунд фильма "проходит" за тик
constexpr int kSeekForwardSec = 5 * kSecondsInMinute;   // перемотка вперёд, с
constexpr int kSeekBackwardSec = 5 * kSecondsInMinute;  // перемотка назад, с
constexpr int kTrailerDurationSec = 30;          // длительность трейлера в симуляции, с
constexpr int kTrailerStepSec = 5;
constexpr int kTrailerTickMilliseconds = 120;
constexpr int kBrokenPositionSec = -1;           // "плохая" позиция для теста ошибки

constexpr int kMenuBack = 0;
constexpr int kMenuPlayMovie = 1;
constexpr int kMenuPlayTrailer = 2;
constexpr int kMenuSeek = 3;
constexpr int kMenuSavePosition = 4;
constexpr int kMenuResetProgress = 8;
constexpr int kMenuErrorTest = 9;
constexpr int kInvalidChoice = -1;

constexpr int kPauseResume = 1;
constexpr int kPauseSeekForward = 2;
constexpr int kPauseSeekBackward = 3;
constexpr int kPauseEnterMinute = 4;
constexpr int kPauseStopAndSave = 5;

enum class CatalogFilter {
    All,
    FilmsOnly,
    SeriesOnly
};

// ---------------------------------------------------------------------------
//  СВЯЗКА №2: сохранение позиции просмотра.
//  try — в этом файле, catch — в CatalogCatch.inc (подключается ниже).
// ---------------------------------------------------------------------------
bool saveWatchProgressSafely(const WatchProgress& progress) {
    // ======================= НАЧАЛО БЛОКА TRY №2 ==========================
    try {
        // throw рождается внутри Core.cpp (Storage::saveWatchProgress)
        Storage::instance().saveWatchProgress(progress);
        std::cout << "  " << RHS_COLOR_GREEN << "Позиция сохранена: "
                  << formatDuration(progress.lastPositionSec) << " (в " << kUserDataFileName << ")"
                  << RHS_COLOR_RESET << std::endl;
        return true;
    }
#include "CatalogCatch.inc"   // <-- БЛОК CATCH №2 живёт в отдельном файле
    // ======================== КОНЕЦ БЛОКА TRY №2 ==========================
}

// ---------------------------------------------------------------------------
//  Фильтрация и поиск
// ---------------------------------------------------------------------------
std::string filterDescription(CatalogFilter filter) {
    switch (filter) {
        case CatalogFilter::FilmsOnly:  return "только фильмы";
        case CatalogFilter::SeriesOnly: return "только сериалы";
        case CatalogFilter::All:
        default:                        return "все подряд";
    }
}

std::vector<Movie> filterMovies(const std::vector<Movie>& movies, CatalogFilter filter) {
    if (filter == CatalogFilter::All) {
        return movies;
    }
    const bool wantSeries = (filter == CatalogFilter::SeriesOnly);
    std::vector<Movie> filteredMovies;
    filteredMovies.reserve(movies.size());
    for (const Movie& movie : movies) {
        if (movie.isSeries == wantSeries) {
            filteredMovies.push_back(movie);
        }
    }
    return filteredMovies;
}

std::vector<Movie> searchMovies(const std::vector<Movie>& movies, const std::string& searchQuery) {
    const std::string loweredQuery = toLowerCase(searchQuery);
    std::vector<Movie> foundMovies;
    for (const Movie& movie : movies) {
        const std::string haystack = toLowerCase(movie.title + " " + movie.genre);
        if (haystack.find(loweredQuery) != std::string::npos) {
            foundMovies.push_back(movie);
        }
    }
    return foundMovies;
}

// ---------------------------------------------------------------------------
//  Симуляция воспроизведения: несколько тиков полосы прогресса.
//  Любая клавиша прерывает "просмотр" (пауза).
// ---------------------------------------------------------------------------
int playSimulationTicks(int currentPositionSec, int totalPositionSec, int tickCount) {
    int playedTickCount = 0;
    int positionSec = currentPositionSec;
    while (positionSec < totalPositionSec && playedTickCount < tickCount) {
        std::cout << "\r  " << makeProgressBarText(positionSec, totalPositionSec) << std::flush;
        sleepMilliseconds(kPlaybackTickMilliseconds);
        if (consoleKeyPressed()) {
            (void)readConsoleKey();
            break;
        }
        positionSec = std::min(positionSec + kPlaybackStepSec, totalPositionSec);
        ++playedTickCount;
    }
    std::cout << "\r  " << makeProgressBarText(positionSec, totalPositionSec) << std::endl;
    return positionSec;
}

// Ввод позиции вручную (в минутах). Возвращает пустое значение, если ввод отменён.
std::optional<int> promptPositionSec(const Movie& movie) {
    const int maximumMinute = movie.durationSec / kSecondsInMinute;
    std::cout << "  Введите минуту от 0 до " << maximumMinute << ": ";
    const int enteredMinute = readInt(0, maximumMinute, kInvalidChoice);
    if (enteredMinute < 0) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Некорректный ввод — позиция не изменена."
                  << RHS_COLOR_RESET << std::endl;
        return std::nullopt;
    }
    return enteredMinute * kSecondsInMinute;
}

// ---------------------------------------------------------------------------
//  Полноценная "сессия просмотра": автопрокрутка + меню паузы с перемоткой.
//  Возвращает позицию, на которой просмотр остановлен.
// ---------------------------------------------------------------------------
int runPlaybackSimulation(const Movie& movie, int startPositionSec) {
    const int totalPositionSec = movie.durationSec;
    int currentPositionSec = std::clamp(startPositionSec, 0, totalPositionSec);

    std::cout << std::endl;
    printMessageInfo("открываю поток: " + movie.streamUrl);
    if (Storage::instance().hasActiveSubscription()) {
        printMessageSuccess("Подписка активна — полный доступ.");
    } else {
        printMessageWarning("Демо-режим: подписка не активна (оформить — раздел «Оплата подписки»).");
    }
    if (movie.isSeries) {
        printMessageInfo("сериал: " + std::to_string(movie.episodeCount) + " серий по "
                         + formatDuration(movie.durationSec) + "; на экране длительность одной серии");
    }
    printMessageInfo("старт с позиции " + formatDuration(currentPositionSec) + ", любая клавиша — пауза");

    currentPositionSec = playSimulationTicks(currentPositionSec, totalPositionSec, kPlaybackTickCount);

    while (currentPositionSec < totalPositionSec) {
        printBoxTop("Пауза");
        printBoxMenuItem(kPauseResume, "Продолжить", "");
        printBoxMenuItem(kPauseSeekForward, "Вперёд на 5 минут", "");
        printBoxMenuItem(kPauseSeekBackward, "Назад на 5 минут", "");
        printBoxMenuItem(kPauseEnterMinute, "Ввести минуту", "");
        printBoxSeparator();
        printBoxMenuItem(kPauseStopAndSave, "Остановить и сохранить", "");
        printBoxBottom();
        printChoicePrompt();
        const int pauseAction = readInt(kPauseResume, kPauseStopAndSave, kInvalidChoice);
        if (isInputClosed()) {
            break;
        }

        switch (pauseAction) {
            case kPauseResume:
                currentPositionSec = playSimulationTicks(currentPositionSec, totalPositionSec, kPlaybackTickCount);
                break;
            case kPauseSeekForward:
                currentPositionSec = std::min(currentPositionSec + kSeekForwardSec, totalPositionSec);
                std::cout << "  " << RHS_COLOR_GRAY << "Перемотка вперёд: текущая позиция "
                          << formatDuration(currentPositionSec) << RHS_COLOR_RESET << std::endl;
                break;
            case kPauseSeekBackward:
                currentPositionSec = std::max(currentPositionSec - kSeekBackwardSec, 0);
                std::cout << "  " << RHS_COLOR_GRAY << "Перемотка назад: текущая позиция "
                          << formatDuration(currentPositionSec) << RHS_COLOR_RESET << std::endl;
                break;
            case kPauseEnterMinute: {
                const std::optional<int> requestedPositionSec = promptPositionSec(movie);
                if (requestedPositionSec.has_value()) {
                    currentPositionSec = requestedPositionSec.value();
                    std::cout << "  " << RHS_COLOR_GRAY << "Перемотка: текущая позиция "
                              << formatDuration(currentPositionSec) << RHS_COLOR_RESET << std::endl;
                }
                break;
            }
            case kPauseStopAndSave:
                return currentPositionSec;
            default:
                printMessageError("Нет такого действия.");
                break;
        }
    }

    std::cout << "  " << RHS_COLOR_GREEN << "Просмотр завершён." << RHS_COLOR_RESET << std::endl;
    return totalPositionSec;
}

// ---------------------------------------------------------------------------
//  Трейлер: показываем ссылку, коротко "проигрываем" и предлагаем открыть браузер
// ---------------------------------------------------------------------------
void runTrailerScreen(const Movie& movie) {
    printAppHeader();
    printScreenTitle("ТРЕЙЛЕР", movie.title);
    std::cout << "  " << RHS_COLOR_GRAY << "Ссылка: " << RHS_COLOR_WHITE << movie.trailerUrl
              << RHS_COLOR_RESET << std::endl;
    printSeparator('-');

    int trailerPositionSec = 0;
    while (trailerPositionSec <= kTrailerDurationSec) {
        std::cout << "\r  " << makeProgressBarText(trailerPositionSec, kTrailerDurationSec) << std::flush;
        sleepMilliseconds(kTrailerTickMilliseconds);
        if (consoleKeyPressed()) {
            (void)readConsoleKey();
            break;
        }
        trailerPositionSec += kTrailerStepSec;
    }
    std::cout << "\r  " << makeProgressBarText(kTrailerDurationSec, kTrailerDurationSec) << std::endl;
    std::cout << "  " << RHS_COLOR_GREEN << "Трейлер завершён." << RHS_COLOR_RESET << std::endl;

    std::cout << "\n  Открыть эту ссылку в браузере? [1 — да, 0 — нет]: ";
    const int userChoice = readInt(0, 1, 0);
    if (userChoice == 1) {
        if (openUrlInBrowser(movie.trailerUrl)) {
            std::cout << "  " << RHS_COLOR_GREEN << "Ссылка открыта в браузере." << RHS_COLOR_RESET << std::endl;
        } else {
            std::cout << "  " << RHS_COLOR_YELLOW
                      << "Не удалось открыть браузер — скопируйте ссылку выше вручную."
                      << RHS_COLOR_RESET << std::endl;
        }
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Просмотр с сохранением позиции (обычный пункт меню 1)
// ---------------------------------------------------------------------------
void runWatchSession(const Movie& movie) {
    const std::optional<WatchProgress> savedProgress = Storage::instance().findWatchProgress(movie.id);
    const int startPositionSec = savedProgress.has_value() ? savedProgress->lastPositionSec : 0;

    const int finalPositionSec = runPlaybackSimulation(movie, startPositionSec);

    WatchProgress updatedProgress;
    updatedProgress.movieId = movie.id;
    updatedProgress.lastPositionSec = finalPositionSec;
    updatedProgress.updatedAt = currentTimestamp();
    saveWatchProgressSafely(updatedProgress);   // try + CatalogCatch.inc
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Список каталога с фильтром и/или поисковым запросом
// ---------------------------------------------------------------------------
void runCatalogListScreen(CatalogFilter selectedFilter, const std::string& searchQuery) {
    while (true) {
        printAppHeader();
        std::string subtitle = "фильтр: " + filterDescription(selectedFilter);
        if (!searchQuery.empty()) {
            subtitle += "  ·  поиск: «" + searchQuery + "»";
        }
        printScreenTitle("КАТАЛОГ", subtitle);

        std::vector<Movie> shownMovies = filterMovies(Storage::instance().getMovieCatalog(), selectedFilter);
        if (!searchQuery.empty()) {
            shownMovies = searchMovies(shownMovies, searchQuery);
        }
        printMovieTable(shownMovies);
        printSeparator('-');

        if (shownMovies.empty()) {
            std::cout << "  0 — назад" << std::endl;
            printChoicePrompt();
            (void)readInt(0, 0, 0);
            return;
        }

        std::cout << "  Введите номер строки (1—" << shownMovies.size()
                  << "), чтобы открыть карточку; 0 — назад: ";
        const int enteredPosition = readInt(0, static_cast<int>(shownMovies.size()), kInvalidChoice);
        if (isInputClosed() || enteredPosition == kMenuBack) {
            return;
        }
        if (enteredPosition < 1 || enteredPosition > static_cast<int>(shownMovies.size())) {
            std::cout << "  " << RHS_COLOR_RED << "Нет такой строки в списке." << RHS_COLOR_RESET << std::endl;
            waitForEnter();
            continue;
        }
        openMovieScreen(shownMovies[static_cast<std::size_t>(enteredPosition) - 1].id);
    }
}

} // anonymous namespace

// ===========================================================================
//  Экран фильма. Вызывается и из каталога, и из подборки «Топ-250».
// ===========================================================================
bool openMovieScreen(int movieId) {
    const std::optional<Movie> foundMovie = Storage::instance().findMovie(movieId);
    if (!foundMovie.has_value()) {
        std::cout << "  " << RHS_COLOR_RED << "Фильм с таким id не найден." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return false;
    }
    const Movie& movie = foundMovie.value();

    while (true) {
        printAppHeader();
        printMovieCard(movie);

        printBoxTop("Что делаем с этим фильмом?");
        printBoxMenuItem(kMenuPlayMovie, "Смотреть", "симуляция потока, позиция сохраняется");
        printBoxMenuItem(kMenuPlayTrailer, "Смотреть трейлер", "откроется ссылка на трейлер");
        printBoxMenuItem(kMenuSeek, "Перемотать на позицию", "ввод минуты вручную");
        printBoxMenuItem(kMenuSavePosition, "Сохранить позицию в файл", kUserDataFileName);
        printBoxMenuItem(kMenuResetProgress, "Сбросить прогресс просмотра", "");
        printBoxSeparator();
        printBoxMenuItem(kMenuErrorTest, "Тест ошибки", "записать позицию -1");
        printBoxMenuItem(kMenuBack, "Назад", "к списку");
        printBoxBottom();
        printChoicePrompt();

        const int menuChoice = readInt(kMenuBack, kMenuErrorTest, kInvalidChoice);
        if (isInputClosed()) {
            return true;
        }

        switch (menuChoice) {
            case kMenuPlayMovie:
                runWatchSession(movie);
                break;

            case kMenuPlayTrailer:
                runTrailerScreen(movie);
                break;

            case kMenuSeek: {
                const std::optional<int> requestedPositionSec = promptPositionSec(movie);
                if (!requestedPositionSec.has_value()) {
                    waitForEnter();
                    break;
                }
                WatchProgress movedProgress;
                movedProgress.movieId = movie.id;
                movedProgress.lastPositionSec = requestedPositionSec.value();
                movedProgress.updatedAt = currentTimestamp();
                saveWatchProgressSafely(movedProgress);   // try + CatalogCatch.inc
                waitForEnter();
                break;
            }

            case kMenuSavePosition: {
                const std::optional<WatchProgress> savedProgress = Storage::instance().findWatchProgress(movie.id);
                WatchProgress progressToSave;
                progressToSave.movieId = movie.id;
                progressToSave.lastPositionSec = savedProgress.has_value() ? savedProgress->lastPositionSec : 0;
                progressToSave.updatedAt = currentTimestamp();
                saveWatchProgressSafely(progressToSave);   // try + CatalogCatch.inc
                waitForEnter();
                break;
            }

            case kMenuResetProgress: {
                std::cout << "  " << RHS_COLOR_YELLOW << "Сбросить прогресс? [1 — да, 0 — нет]: ";
                if (readInt(0, 1, 0) != 1) {
                    break;
                }
                WatchProgress resetProgress;
                resetProgress.movieId = movie.id;
                resetProgress.lastPositionSec = 0;
                resetProgress.updatedAt = currentTimestamp();
                saveWatchProgressSafely(resetProgress);   // try + CatalogCatch.inc
                waitForEnter();
                break;
            }

            case kMenuErrorTest: {
                // ------------------------------------------------------------------
                //  ПУНКТ «9 — ТЕСТ ОШИБКИ» (задание преподавателя).
                //  Специально передаём позицию -1: Core.cpp
                //  (Storage::saveWatchProgress) выбросит std::invalid_argument,
                //  а его поймает блок catch из CatalogCatch.inc.
                // ------------------------------------------------------------------
                printAppHeader();
                std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD
                          << "Тест ошибки №2 (связка Catalog.cpp / Core.cpp)"
                          << RHS_COLOR_RESET << std::endl;
                printSeparator('-');
                std::cout << "  Отправляю в Storage::saveWatchProgress позицию "
                          << kBrokenPositionSec << " (заведомо неверные данные)." << std::endl;
                std::cout << "  Ожидаем: throw в Core.cpp, catch в CatalogCatch.inc." << std::endl;
                printSeparator('-');

                WatchProgress brokenProgress;
                brokenProgress.movieId = movie.id;
                brokenProgress.lastPositionSec = kBrokenPositionSec;   // намеренно неверные данные
                brokenProgress.updatedAt = currentTimestamp();

                const bool isSaved = saveWatchProgressSafely(brokenProgress);
                if (!isSaved) {
                    std::cout << RHS_COLOR_GREEN << "\n  Именно так и должно быть: исключение поймано, "
                              << "приложение продолжает работу." << RHS_COLOR_RESET << std::endl;
                }
                waitForEnter();
                break;
            }

            case kMenuBack:
                return true;

            default:
                printMessageError("Нет такого пункта меню.");
                waitForEnter();
                break;
        }
    }
}

// ===========================================================================
//  Точка входа модуля «Каталог фильмов и сериалов»
// ===========================================================================
void runCatalogModule() {
    while (true) {
        const std::vector<Movie> allMovies = Storage::instance().getMovieCatalog();
        const std::size_t filmCount = filterMovies(allMovies, CatalogFilter::FilmsOnly).size();
        const std::size_t seriesCount = filterMovies(allMovies, CatalogFilter::SeriesOnly).size();

        printAppHeader();
        printScreenTitle("ВЫБОР ФИЛЬМА ИЛИ СЕРИАЛА", "каталог, поиск, карточки");
        printBoxTop("Что смотрим?");
        printBoxMenuItem(1, "Все фильмы и сериалы", std::to_string(allMovies.size()) + " в каталоге");
        printBoxMenuItem(2, "Только фильмы", std::to_string(filmCount) + " шт.");
        printBoxMenuItem(3, "Только сериалы", std::to_string(seriesCount) + " шт.");
        printBoxMenuItem(4, "Поиск по названию или жанру", "");
        printBoxSeparator();
        printBoxMenuItem(kMenuBack, "Назад в главное меню", "");
        printBoxBottom();
        printMessageInfo("добавление, изменение и удаление фильмов — пункт 5 главного меню (панель администратора)");
        printChoicePrompt();

        const int menuChoice = readInt(kMenuBack, 4, kInvalidChoice);
        if (isInputClosed()) {
            return;
        }

        switch (menuChoice) {
            case 1:
                runCatalogListScreen(CatalogFilter::All, std::string());
                break;
            case 2:
                runCatalogListScreen(CatalogFilter::FilmsOnly, std::string());
                break;
            case 3:
                runCatalogListScreen(CatalogFilter::SeriesOnly, std::string());
                break;
            case 4: {
                printAppHeader();
                const std::string searchQuery = readLine("  Введите часть названия или жанра: ");
                if (isInputClosed() || searchQuery.empty()) {
                    break;
                }
                runCatalogListScreen(CatalogFilter::All, searchQuery);
                break;
            }
            case kMenuBack:
                return;
            default:
                printMessageError("Нет такого пункта меню.");
                waitForEnter();
                break;
        }
    }
}

} // namespace redhead
