// ===========================================================================
//  AccountCatch.inc — БЛОК CATCH №1 (физически отдельный файл!)
//
//  Этот файл НЕ собирается отдельно: он подключается директивой
//  #include "AccountCatch.inc" внутри функции saveUserProfileSafely()
//  в Account.cpp — сразу после закрывающей скобки блока try.
//
//  Поток управления:
//    Account.cpp:  try { Storage::instance().saveUserProfile(...); }
//    Core.cpp:     Storage::saveUserProfile(...) -> throw std::invalid_argument
//                                                    / throw std::runtime_error
//    AccountCatch.inc: catch (const std::exception& error) { ... }
//
//  Так как в C++ try и catch обязаны находиться в одной функции, блок catch
//  вынесен в отдельный файл и подставлен в ту же функцию через #include.
// ===========================================================================
catch (const std::exception& error) {
    std::cout << RHS_COLOR_RED << "\n  [!] Личный кабинет: профиль не сохранён." << RHS_COLOR_RESET << std::endl;
    std::cout << RHS_COLOR_GRAY << "      Причина (брошено в Core.cpp): " << error.what()
              << RHS_COLOR_RESET << std::endl;
    return false;
}
