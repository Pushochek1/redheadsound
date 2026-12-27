// ===========================================================================
//  CatalogCatch.inc — БЛОК CATCH №2 (физически отдельный файл!)
//
//  Этот файл НЕ собирается отдельно: он подключается директивой
//  #include "CatalogCatch.inc" внутри функции saveWatchProgressSafely()
//  в Catalog.cpp — сразу после закрывающей скобки блока try.
//
//  Поток управления:
//    Catalog.cpp:  try { Storage::instance().saveWatchProgress(progress); }
//    Core.cpp:     Storage::saveWatchProgress(...) -> throw std::invalid_argument
//                                                    (позиция < 0 или нет такого id)
//                                                 -> throw std::runtime_error
//                                                    (не удалось записать userdata.tsv)
//    CatalogCatch.inc: catch (const std::exception& error) { ... }
//
//  Как проверить: в каталоге открыть любой фильм -> пункт «9 — тест ошибки».
//  Он отправляет в Core.cpp позицию -1, и сюда прилетает исключение.
// ===========================================================================
catch (const std::exception& error) {
    std::cout << RHS_COLOR_RED << "\n  [!] Каталог: позиция просмотра не сохранена."
              << RHS_COLOR_RESET << std::endl;
    std::cout << RHS_COLOR_GRAY << "      Причина (брошено в Core.cpp): " << error.what()
              << RHS_COLOR_RESET << std::endl;
    return false;
}
