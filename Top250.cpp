// ===========================================================================
//  RedHeadSound — локальный консольный онлайн-кинотеатр (C++17, MSVC 2022)
//  Файл: Top250.cpp — МОДУЛЬ 4 «Подборка Топ-250» (срез из 4 фильмов)
//
//  Модуль показывает верхушку рейтинга (места 1—4) и открывает тот же экран
//  фильма, что и каталог (openMovieScreen из Catalog.cpp). Поэтому просмотр
//  из «Топ-250» тоже сохраняет позицию и тоже умеет показать пункт
//  «9 — тест ошибки» (связка try/catch №2).
// ===========================================================================

#include "Core.h"

#include <iomanip>
#include <optional>
#include <string>
#include <vector>

namespace redhead {
namespace {

// ---------------------------------------------------------------------------
//  Именованные константы модуля
// ---------------------------------------------------------------------------
constexpr int kMenuBack = 0;
constexpr int kInvalidChoice = -1;

void printRankedSlice(const std::vector<Movie>& topMovies) {
    int displayedRank = 0;
    for (const Movie& movie : topMovies) {
        ++displayedRank;
        std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << '#' << displayedRank << RHS_COLOR_RESET
                  << "  " << RHS_COLOR_BRIGHT_RED << movieKindLabel(movie) << RHS_COLOR_RESET
                  << ' ' << RHS_COLOR_WHITE << movie.title << RHS_COLOR_RESET
                  << RHS_COLOR_GRAY << " (" << movie.releaseYear << ", " << movie.genre << ')'
                  << RHS_COLOR_RESET << std::endl;

        std::cout << "      " << RHS_COLOR_GRAY << "рейтинг " << RHS_COLOR_YELLOW
                  << std::fixed << std::setprecision(1) << movie.rating << std::defaultfloat
                  << RHS_COLOR_GRAY << "  ·  ";
        if (movie.isSeries) {
            std::cout << movie.episodeCount << " серий по " << formatDuration(movie.durationSec);
        } else {
            std::cout << formatDuration(movie.durationSec);
        }
        std::cout << RHS_COLOR_RESET << std::endl;

        const std::optional<WatchProgress> savedProgress = Storage::instance().findWatchProgress(movie.id);
        if (savedProgress.has_value() && savedProgress->lastPositionSec > 0) {
            printProgressBar(savedProgress->lastPositionSec, movie.durationSec);
        } else {
            std::cout << "      " << RHS_COLOR_GRAY << "прогресс: не начат" << RHS_COLOR_RESET << std::endl;
        }
    }
}

// Статистика по срезу: сколько фильмов среза уже смотрят или досмотрели.
void printSliceStatistics(const std::vector<Movie>& topMovies) {
    int startedCount = 0;
    int finishedCount = 0;
    for (const Movie& movie : topMovies) {
        const std::optional<WatchProgress> savedProgress = Storage::instance().findWatchProgress(movie.id);
        if (!savedProgress.has_value() || savedProgress->lastPositionSec <= 0) {
            continue;
        }
        ++startedCount;
        if (savedProgress->lastPositionSec >= movie.durationSec) {
            ++finishedCount;
        }
    }
    std::cout << "  " << RHS_COLOR_GRAY << "Начато просмотров в подборке: " << startedCount
              << ", из них досмотрено до конца: " << finishedCount << RHS_COLOR_RESET << std::endl;
}

} // anonymous namespace

// ===========================================================================
//  Точка входа модуля «Топ-250»
// ===========================================================================
void runTop250Module() {
    while (true) {
        const std::vector<Movie> topMovies = Storage::instance().getTop250Slice();

        printAppHeader();
        std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "ПОДБОРКА «ТОП-250»"
                  << RHS_COLOR_RESET << RHS_COLOR_GRAY << "  |  срез: первые "
                  << kTop250SliceSize << " места" << RHS_COLOR_RESET << std::endl;
        printUserStatusLine(Storage::instance().getUserProfile());
        printSeparator('-');

        if (topMovies.empty()) {
            std::cout << "  " << RHS_COLOR_YELLOW << "Подборка пуста." << RHS_COLOR_RESET << std::endl;
            waitForEnter();
            return;
        }

        printRankedSlice(topMovies);
        printSeparator('-');
        printSliceStatistics(topMovies);
        std::cout << "\n  Введите номер места (1—" << topMovies.size()
                  << "), чтобы открыть карточку фильма; 0 — назад: ";

        const int enteredPosition = readInt(0, static_cast<int>(topMovies.size()), kInvalidChoice);
        if (isInputClosed() || enteredPosition == kMenuBack) {
            return;
        }
        if (enteredPosition < 1 || enteredPosition > static_cast<int>(topMovies.size())) {
            std::cout << "  " << RHS_COLOR_RED << "В подборке нет такого места." << RHS_COLOR_RESET << std::endl;
            waitForEnter();
            continue;
        }

        openMovieScreen(topMovies[static_cast<std::size_t>(enteredPosition) - 1].id);
    }
}

} // namespace redhead
