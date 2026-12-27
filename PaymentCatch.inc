// ===========================================================================
//  PaymentCatch.inc — БЛОК CATCH №3 (физически отдельный файл!)
//
//  Этот файл НЕ собирается отдельно: он подключается директивой
//  #include "PaymentCatch.inc" внутри функции saveUserProfileSafely()
//  в Payment.cpp — сразу после закрывающей скобки блока try.
//
//  Поток управления:
//    Payment.cpp:  try { Storage::instance().saveUserProfile(user); }
//    Core.cpp:     Storage::saveUserProfile(...) -> throw std::invalid_argument
//                                                  / throw std::runtime_error
//                  Storage::flushToDisk()        -> throw std::runtime_error
//    PaymentCatch.inc: catch (const std::exception& error) { ... }
//
//  Как проверить: раздел «Оплата подписки» -> пункт «9 — тест ошибки».
// ===========================================================================
catch (const std::exception& error) {
    std::cout << RHS_COLOR_RED << "\n  [!] Оплата: профиль не сохранён, подписка не активирована."
              << RHS_COLOR_RESET << std::endl;
    std::cout << RHS_COLOR_GRAY << "      Причина (брошено в Core.cpp): " << error.what()
              << RHS_COLOR_RESET << std::endl;
    return false;
}
