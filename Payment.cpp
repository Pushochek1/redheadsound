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
    printBoxTop("Тарифы RedHeadSound");
    printBoxMenuItem(kMenuItemMonth, "«" + planToRussianText(SubscriptionPlan::Month) + "»",
                     std::to_string(planPriceRub(SubscriptionPlan::Month)) + " руб. / "
                         + std::to_string(planDurationDays(SubscriptionPlan::Month)) + " дн.");
    printBoxMenuItem(kMenuItemQuarter, "«" + planToRussianText(SubscriptionPlan::Quarter) + "»",
                     std::to_string(planPriceRub(SubscriptionPlan::Quarter)) + " руб. / "
                         + std::to_string(planDurationDays(SubscriptionPlan::Quarter)) + " дн. · выгоднее на 17%");
    printBoxMenuItem(kMenuItemYear, "«" + planToRussianText(SubscriptionPlan::Year) + "»",
                     std::to_string(planPriceRub(SubscriptionPlan::Year)) + " руб. / "
                         + std::to_string(planDurationDays(SubscriptionPlan::Year)) + " дн. · выгоднее на 37%");
    printBoxBottom();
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
    printScreenTitle("ОПЛАТА ПОДПИСКИ", "");
    printBoxTop("Выбранный тариф");
    printBoxLine(std::string(RHS_COLOR_BRIGHT_RED) + RHS_COLOR_BOLD + planToRussianText(selectedPlan)
                 + RHS_COLOR_RESET + RHS_COLOR_GRAY + "  ·  " + std::to_string(durationDays)
                 + " дн.  ·  " + RHS_COLOR_RESET + RHS_COLOR_WHITE + std::to_string(priceRub)
                 + " руб." + RHS_COLOR_RESET);
    printBoxBottom();

    printBoxTop("Способ оплаты");
    printBoxMenuItem(kPaymentMethodCard, "банковская карта", "");
    printBoxMenuItem(kPaymentMethodSbp, "СБП (по QR-коду)", "");
    printBoxMenuItem(kPaymentMethodWallet, "электронный кошелёк", "");
    printBoxSeparator();
    printBoxMenuItem(kConfirmNo, "Отмена", "");
    printBoxBottom();
    printChoicePrompt();

    const int paymentMethod = readInt(kConfirmNo, kPaymentMethodWallet, kInvalidChoice);
    if (isInputClosed() || paymentMethod == kConfirmNo) {
        printMessageWarning("Оплата отменена.");
        waitForEnter();
        return;
    }
    if (paymentMethod == kInvalidChoice) {
        printMessageError("Нет такого способа оплаты.");
        waitForEnter();
        return;
    }

    if (paymentMethod == kPaymentMethodCard) {
        const std::string cardNumber = readLine("  Номер карты (16 цифр, Enter — отмена): ");
        if (isInputClosed() || cardNumber.empty()) {
            printMessageWarning("Оплата отменена.");
            waitForEnter();
            return;
        }
        if (!isCardNumberValid(cardNumber)) {
            printMessageError("Номер карты должен состоять ровно из 16 цифр.");
            waitForEnter();
            return;
        }
    }

    std::cout << "\n  Списать " << RHS_COLOR_WHITE << priceRub << " руб." << RHS_COLOR_RESET
              << RHS_COLOR_GRAY << " (" << paymentMethodName(paymentMethod) << ")? " << RHS_COLOR_RESET
              << "[1 — да, 0 — нет]: ";
    if (readInt(kConfirmNo, kConfirmYes, kConfirmNo) != kConfirmYes) {
        printMessageWarning("Оплата отменена пользователем.");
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
        printMessageError("Ошибка: пользователь не вошёл в личный кабинет.");
        waitForEnter();
        return;
    }

    // Если подписка ещё действует — продлеваем её от текущей даты окончания.
    std::string newValidUntilDate;
    if (workingUser.plan != SubscriptionPlan::None && isDateNotExpired(workingUser.subscriptionValidUntil)) {
        newValidUntilDate = addDaysToDateText(workingUser.subscriptionValidUntil, durationDays);
        printMessageInfo("подписка продлевается с " + workingUser.subscriptionValidUntil);
    } else {
        newValidUntilDate = addDaysToDateText(currentDateText(), durationDays);
    }

    workingUser.plan = selectedPlan;
    workingUser.subscriptionValidUntil = newValidUntilDate;
    workingUser.isLoggedIn = true;

    // ---- сохранение профиля: try здесь, catch в PaymentCatch.inc ----------
    if (!saveUserProfileSafely(workingUser)) {
        printMessageWarning("Подписка активирована в памяти, но файл записать не удалось.");
        waitForEnter();
        return;
    }

    printMessageSuccess("Оплата принята.");
    printBoxTop("Чек");
    printBoxLine(std::string(RHS_COLOR_GRAY) + "операция      " + RHS_COLOR_RESET
                 + RHS_COLOR_WHITE + buildOrderNumber() + RHS_COLOR_RESET);
    printBoxLine(std::string(RHS_COLOR_GRAY) + "тариф         " + RHS_COLOR_RESET
                 + RHS_COLOR_WHITE + planToRussianText(selectedPlan) + RHS_COLOR_RESET);
    printBoxLine(std::string(RHS_COLOR_GRAY) + "сумма         " + RHS_COLOR_RESET
                 + RHS_COLOR_WHITE + std::to_string(priceRub) + " руб." + RHS_COLOR_RESET);
    printBoxLine(std::string(RHS_COLOR_GRAY) + "способ        " + RHS_COLOR_RESET
                 + RHS_COLOR_WHITE + paymentMethodName(paymentMethod) + RHS_COLOR_RESET);
    printBoxLine(std::string(RHS_COLOR_GRAY) + "действует до  " + RHS_COLOR_RESET
                 + RHS_COLOR_BRIGHT_RED + RHS_COLOR_BOLD + newValidUntilDate + RHS_COLOR_RESET
                 + RHS_COLOR_GRAY + "  (дней: " + std::to_string(daysRemainingUntil(newValidUntilDate)) + ")"
                 + RHS_COLOR_RESET);
    printBoxBottom();
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Отмена подписки
// ---------------------------------------------------------------------------
void processCancellation() {
    printAppHeader();
    printScreenTitle("ОТМЕНА ПОДПИСКИ", "тариф станет неактивным");

    User workingUser = Storage::instance().getUserProfile();
    if (!workingUser.isLoggedIn) {
        printMessageWarning("Сначала войдите в личный кабинет.");
        waitForEnter();
        return;
    }
    if (workingUser.plan == SubscriptionPlan::None) {
        printMessageInfo("Активной подписки нет — отменять нечего.");
        waitForEnter();
        return;
    }

    printBoxTop("Текущая подписка");
    printBoxLine(std::string(RHS_COLOR_BRIGHT_RED) + RHS_COLOR_BOLD + planToRussianText(workingUser.plan)
                 + RHS_COLOR_RESET + RHS_COLOR_GRAY + "  ·  действует до " + RHS_COLOR_RESET
                 + RHS_COLOR_WHITE + workingUser.subscriptionValidUntil + RHS_COLOR_RESET);
    printBoxBottom();

    std::cout << "\n  Точно отменить подписку? [1 — да, 0 — нет]: ";
    if (readInt(kConfirmNo, kConfirmYes, kConfirmNo) != kConfirmYes) {
        printMessageInfo("Подписка осталась без изменений.");
        waitForEnter();
        return;
    }

    workingUser.plan = SubscriptionPlan::None;
    workingUser.subscriptionValidUntil.clear();

    if (saveUserProfileSafely(workingUser)) {   // try здесь, catch в PaymentCatch.inc
        printMessageSuccess("Подписка отменена.");
    }
    waitForEnter();
}

// ---------------------------------------------------------------------------
//  Пункт 9 — демонстрация связки Payment.cpp / Core.cpp
// ---------------------------------------------------------------------------
void runPaymentErrorTest() {
    printAppHeader();
    printScreenTitle("ТЕСТ ОШИБКИ №3", "Payment.cpp -> Core.cpp -> PaymentCatch.inc");
    printMessageInfo("Сохраняю профиль без логина: Core.cpp бросит std::invalid_argument,");
    printMessageInfo("его поймает PaymentCatch.inc.");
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

} // anonymous namespace

// ===========================================================================
//  Точка входа модуля «Оплата подписки»
// ===========================================================================
void runPaymentModule() {
    while (true) {
        const User currentUser = Storage::instance().getUserProfile();

        printAppHeader();
        printScreenTitle("ОПЛАТА ПОДПИСКИ", "тарифы и срок действия");

        if (!currentUser.isLoggedIn) {
            printSeparator('-');
            printMessageWarning("Чтобы оформить подписку, нужно войти в личный кабинет.");
            std::cout << "\n  Войти сейчас? [1 — да, 0 — назад]: ";
            if (readInt(kConfirmNo, kConfirmYes, kConfirmNo) == kConfirmYes) {
                runAccountModule();
                continue;
            }
            return;
        }

        printSeparator('-');
        printPlanTable();
        printBoxTop();
        printBoxMenuItem(kMenuItemCancelSubscription, "Отменить подписку");
        printBoxMenuItem(kMenuItemErrorTest, "Тест ошибки", "сохранение без логина");
        printBoxMenuItem(kMenuItemBack, "Назад в главное меню");
        printBoxBottom();
        printChoicePrompt();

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
                printMessageError("Нет такого пункта меню.");
                waitForEnter();
                break;
        }
    }
}

} // namespace redhead
