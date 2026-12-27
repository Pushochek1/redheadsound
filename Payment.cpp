// ===========================================================================
//  RedHeadSound — локальный консольный онлайн-кинотеатр (C++17, MSVC 2022)
//  Файл: Payment.cpp — МОДУЛЬ 3 «Оплата подписки»
//
//  Здесь находится СВЯЗКА №3 задания преподавателя:
//    try   -> функция saveUserProfileSafely() в этом файле (Payment.cpp);
//    throw -> Storage::saveUserProfile() в файле Core.cpp;
//    catch -> файл PaymentCatch.inc, подключённый через #include внутри функции.
// ===========================================================================

#include "Core.h"

#include <cctype>
#include <string>

namespace redhead {
namespace {

// ---------------------------------------------------------------------------
//  Именованные константы модуля
// ---------------------------------------------------------------------------
constexpr int kMenuItemMonth = 1;
constexpr int kMenuItemQuarter = 2;
constexpr int kMenuItemYear = 3;
constexpr int kMenuItemCancelSubscription = 4;
constexpr int kMenuItemErrorTest = 9;
constexpr int kMenuItemBack = 0;
constexpr int kInvalidChoice = -1;

constexpr int kPaymentMethodCard = 1;
constexpr int kPaymentMethodSbp = 2;
constexpr int kPaymentMethodWallet = 3;
constexpr int kPaymentSimulationStepCount = 4;
constexpr int kPaymentSimulationStepMilliseconds = 260;
constexpr std::size_t kCardNumberLength = 16;

constexpr int kConfirmYes = 1;
constexpr int kConfirmNo = 0;

// ---------------------------------------------------------------------------
//  СВЯЗКА №3: сохранение профиля после оплаты.
//  try — в этом файле, catch — PaymentCatch.inc (подключается ниже).
// ---------------------------------------------------------------------------
bool saveUserProfileSafely(const User& userProfile) {
    // ======================= НАЧАЛО БЛОКА TRY №3 ==========================
    try {
        // throw рождается внутри Core.cpp (Storage::saveUserProfile / flushToDisk)
        Storage::instance().saveUserProfile(userProfile);
        return true;
    }
#include "PaymentCatch.inc"   // <-- БЛОК CATCH №3 живёт в отдельном файле
    // ======================== КОНЕЦ БЛОКА TRY №3 ==========================
}

SubscriptionPlan planForMenuItem(int menuItem) {
    switch (menuItem) {
        case kMenuItemMonth:   return SubscriptionPlan::Month;
        case kMenuItemQuarter: return SubscriptionPlan::Quarter;
        case kMenuItemYear:    return SubscriptionPlan::Year;
        default:               return SubscriptionPlan::None;
    }
}

std::string paymentMethodName(int paymentMethod) {
    switch (paymentMethod) {
        case kPaymentMethodCard:   return "банковская карта";
        case kPaymentMethodSbp:    return "СБП (по QR-коду)";
        case kPaymentMethodWallet: return "электронный кошелёк";
        default:                   return "неизвестный способ";
    }
}

void printPlanTable() {
    std::cout << "  " << RHS_COLOR_WHITE << "Тарифы RedHeadSound:" << RHS_COLOR_RESET << std::endl;
    std::cout << "   " << kMenuItemMonth << " — «" << planToRussianText(SubscriptionPlan::Month) << "»: "
              << planPriceRub(SubscriptionPlan::Month) << " руб. / "
              << planDurationDays(SubscriptionPlan::Month) << " дн." << std::endl;
    std::cout << "   " << kMenuItemQuarter << " — «" << planToRussianText(SubscriptionPlan::Quarter) << "»: "
              << planPriceRub(SubscriptionPlan::Quarter) << " руб. / "
              << planDurationDays(SubscriptionPlan::Quarter) << " дн."
              << RHS_COLOR_GREEN << "  (выгоднее на 17%)" << RHS_COLOR_RESET << std::endl;
    std::cout << "   " << kMenuItemYear << " — «" << planToRussianText(SubscriptionPlan::Year) << "»: "
              << planPriceRub(SubscriptionPlan::Year) << " руб. / "
              << planDurationDays(SubscriptionPlan::Year) << " дн."
              << RHS_COLOR_GREEN << "  (выгоднее на 37%)" << RHS_COLOR_RESET << std::endl;
}

// Проверка номера карты: ровно 16 цифр, без пробелов и букв.
bool isCardNumberValid(const std::string& cardNumber) {
    if (cardNumber.size() != kCardNumberLength) {
        return false;
    }
    for (const char symbol : cardNumber) {
        if (std::isdigit(static_cast<unsigned char>(symbol)) == 0) {
            return false;
        }
    }
    return true;
}

std::string buildOrderNumber() {
    // Номер операции собираем из отметки времени: только цифры.
    const std::string stampText = currentTimestamp();
    std::string digits;
    for (const char symbol : stampText) {
        if (std::isdigit(static_cast<unsigned char>(symbol)) != 0) {
            digits.push_back(symbol);
        }
    }
    return "RHS-" + digits;
}

// ---------------------------------------------------------------------------
//  Покупка тарифа
// ---------------------------------------------------------------------------
void processPurchase(SubscriptionPlan selectedPlan) {
    const int priceRub = planPriceRub(selectedPlan);
    const int durationDays = planDurationDays(selectedPlan);

    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "ОПЛАТА ПОДПИСКИ"
              << RHS_COLOR_RESET << std::endl;
    printSeparator('-');
    std::cout << "  Тариф: " << RHS_COLOR_BRIGHT_RED << planToRussianText(selectedPlan) << RHS_COLOR_RESET
              << RHS_COLOR_GRAY << "  |  " << durationDays << " дн.  |  "
              << RHS_COLOR_WHITE << priceRub << " руб." << RHS_COLOR_RESET << std::endl;
    printSeparator('-');

    std::cout << "  Способ оплаты:" << std::endl;
    std::cout << "   " << kPaymentMethodCard << " — банковская карта" << std::endl;
    std::cout << "   " << kPaymentMethodSbp << " — СБП (по QR-коду)" << std::endl;
    std::cout << "   " << kPaymentMethodWallet << " — электронный кошелёк" << std::endl;
    std::cout << "   0 — отмена" << std::endl;
    std::cout << "\n  Ваш выбор: ";

    const int paymentMethod = readInt(kConfirmNo, kPaymentMethodWallet, kInvalidChoice);
    if (isInputClosed() || paymentMethod == kConfirmNo) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Оплата отменена." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }
    if (paymentMethod == kInvalidChoice) {
        std::cout << "  " << RHS_COLOR_RED << "Нет такого способа оплаты." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    if (paymentMethod == kPaymentMethodCard) {
        const std::string cardNumber = readLine("  Номер карты (16 цифр, Enter — отмена): ");
        if (isInputClosed() || cardNumber.empty()) {
            std::cout << "  " << RHS_COLOR_YELLOW << "Оплата отменена." << RHS_COLOR_RESET << std::endl;
            waitForEnter();
            return;
        }
        if (!isCardNumberValid(cardNumber)) {
            std::cout << "  " << RHS_COLOR_RED
                      << "Номер карты должен состоять ровно из 16 цифр." << RHS_COLOR_RESET << std::endl;
            waitForEnter();
            return;
        }
    }

    std::cout << "\n  Списать " << RHS_COLOR_WHITE << priceRub << " руб." << RHS_COLOR_RESET
              << " (" << paymentMethodName(paymentMethod) << ")? [1 — да, 0 — нет]: ";
    if (readInt(kConfirmNo, kConfirmYes, kConfirmNo) != kConfirmYes) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Оплата отменена пользователем."
                  << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    // Имитация обращения к платёжному шлюзу (локально, поэтому быстро).
    std::cout << "\n  Провожу платёж";
    for (int stepIndex = 0; stepIndex < kPaymentSimulationStepCount; ++stepIndex) {
        std::cout << '.' << std::flush;
        sleepMilliseconds(kPaymentSimulationStepMilliseconds);
    }
    std::cout << " " << RHS_COLOR_GREEN << "успешно" << RHS_COLOR_RESET << std::endl;

    User workingUser = Storage::instance().getUserProfile();
    if (!workingUser.isLoggedIn) {
        std::cout << "  " << RHS_COLOR_RED << "Ошибка: пользователь не вошёл в личный кабинет."
                  << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    // Если подписка ещё действует — продлеваем её от текущей даты окончания.
    std::string newValidUntilDate;
    if (workingUser.plan != SubscriptionPlan::None && isDateNotExpired(workingUser.subscriptionValidUntil)) {
        newValidUntilDate = addDaysToDateText(workingUser.subscriptionValidUntil, durationDays);
        std::cout << "  " << RHS_COLOR_GRAY << "Подписка продлевается с "
                  << workingUser.subscriptionValidUntil << RHS_COLOR_RESET << std::endl;
    } else {
        newValidUntilDate = addDaysToDateText(currentDateText(), durationDays);
    }

    workingUser.plan = selectedPlan;
    workingUser.subscriptionValidUntil = newValidUntilDate;
    workingUser.isLoggedIn = true;

    // ---- сохранение профиля: try здесь, catch в PaymentCatch.inc ----------
    if (!saveUserProfileSafely(workingUser)) {
        std::cout << "  " << RHS_COLOR_YELLOW
                  << "Подписка активирована в памяти, но файл записать не удалось."
                  << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    printSeparator('-');
    std::cout << "  " << RHS_COLOR_GREEN << RHS_COLOR_BOLD << "Оплата принята." << RHS_COLOR_RESET << std::endl;
    std::cout << "  Операция:   " << RHS_COLOR_WHITE << buildOrderNumber() << RHS_COLOR_RESET << std::endl;
    std::cout << "  Тариф:      " << RHS_COLOR_WHITE << planToRussianText(selectedPlan) << RHS_COLOR_RESET << std::endl;
    std::cout << "  Сумма:      " << RHS_COLOR_WHITE << priceRub << " руб." << RHS_COLOR_RESET << std::endl;
    std::cout << "  Способ:     " << RHS_COLOR_WHITE << paymentMethodName(paymentMethod) << RHS_COLOR_RESET << std::endl;
    std::cout << "  Действует до: " << RHS_COLOR_BRIGHT_RED << newValidUntilDate << RHS_COLOR_RESET
              << RHS_COLOR_GRAY << " (осталось дней: " << daysRemainingUntil(newValidUntilDate) << ')'
              << RHS_COLOR_RESET << std::endl;
    printSeparator('-');
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Отмена подписки
// ---------------------------------------------------------------------------
void processCancellation() {
    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "ОТМЕНА ПОДПИСКИ"
              << RHS_COLOR_RESET << std::endl;
    printSeparator('-');

    User workingUser = Storage::instance().getUserProfile();
    if (!workingUser.isLoggedIn) {
        std::cout << "  " << RHS_COLOR_YELLOW << "Сначала войдите в личный кабинет."
                  << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }
    if (workingUser.plan == SubscriptionPlan::None) {
        std::cout << "  " << RHS_COLOR_GRAY << "Активной подписки нет — отменять нечего."
                  << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    std::cout << "  Текущий тариф: " << RHS_COLOR_WHITE << planToRussianText(workingUser.plan)
              << RHS_COLOR_RESET << RHS_COLOR_GRAY << ", действует до "
              << workingUser.subscriptionValidUntil << RHS_COLOR_RESET << std::endl;
    std::cout << "\n  Точно отменить подписку? [1 — да, 0 — нет]: ";
    if (readInt(kConfirmNo, kConfirmYes, kConfirmNo) != kConfirmYes) {
        std::cout << "  " << RHS_COLOR_GRAY << "Подписка осталась без изменений." << RHS_COLOR_RESET << std::endl;
        waitForEnter();
        return;
    }

    workingUser.plan = SubscriptionPlan::None;
    workingUser.subscriptionValidUntil.clear();

    if (saveUserProfileSafely(workingUser)) {   // try здесь, catch в PaymentCatch.inc
        std::cout << "  " << RHS_COLOR_GREEN << "Подписка отменена." << RHS_COLOR_RESET << std::endl;
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Пункт 9 — демонстрация связки Payment.cpp / Core.cpp
// ---------------------------------------------------------------------------
void runPaymentErrorTest() {
    printAppHeader();
    std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD
              << "Тест ошибки №3 (связка Payment.cpp / Core.cpp)"
              << RHS_COLOR_RESET << std::endl;
    printSeparator('-');
    std::cout << "  Сохраняю профиль без логина: Core.cpp бросит std::invalid_argument,"
              << std::endl;
    std::cout << "  его поймает PaymentCatch.inc." << std::endl;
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
//  Точка входа модуля «Оплата подписки»
// ===========================================================================
void runPaymentModule() {
    while (true) {
        const User currentUser = Storage::instance().getUserProfile();

        printAppHeader();
        std::cout << "  " << RHS_COLOR_RED << RHS_COLOR_BOLD << "ОПЛАТА ПОДПИСКИ"
                  << RHS_COLOR_RESET << std::endl;
        printUserStatusLine(currentUser);

        if (!currentUser.isLoggedIn) {
            printSeparator('-');
            std::cout << "  " << RHS_COLOR_YELLOW
                      << "Чтобы оформить подписку, нужно войти в личный кабинет."
                      << RHS_COLOR_RESET << std::endl;
            std::cout << "\n  Войти сейчас? [1 — да, 0 — назад]: ";
            if (readInt(kConfirmNo, kConfirmYes, kConfirmNo) == kConfirmYes) {
                runAccountModule();
                continue;
            }
            return;
        }

        printSeparator('-');
        printPlanTable();
        std::cout << "   " << kMenuItemCancelSubscription << " — Отменить подписку" << std::endl;
        std::cout << "   " << kMenuItemErrorTest << " — Тест ошибки (сохранение профиля без логина)" << std::endl;
        std::cout << "   " << kMenuItemBack << " — Назад в главное меню" << std::endl;
        std::cout << "\n  Ваш выбор: ";

        const int menuChoice = readInt(kMenuItemBack, kMenuItemErrorTest, kInvalidChoice);
        if (isInputClosed()) {
            return;
        }

        switch (menuChoice) {
            case kMenuItemMonth:
            case kMenuItemQuarter:
            case kMenuItemYear:
                processPurchase(planForMenuItem(menuChoice));
                break;
            case kMenuItemCancelSubscription:
                processCancellation();
                break;
            case kMenuItemErrorTest:
                runPaymentErrorTest();
                break;
            case kMenuItemBack:
                return;
            default:
                std::cout << "  " << RHS_COLOR_RED << "Нет такого пункта меню." << RHS_COLOR_RESET << std::endl;
                waitForEnter();
                break;
        }
    }
}

} // namespace redhead
