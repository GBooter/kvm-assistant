#include "base/uitokens.h"

#include <cstdio>

namespace {

int checks = 0;
int failures = 0;

void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", what);
    }
}

} // namespace

int main(int, char **)
{
    check(uitokens::errorColor() == QStringLiteral("#c62828"),
          "error token matches the dominant legacy red");
    check(uitokens::successColor() == QStringLiteral("#2e7d32"),
          "success token matches the legacy green");
    check(uitokens::errorTextStyle() == QStringLiteral("color: #c62828;"),
          "error style is a complete stylesheet");
    check(uitokens::successTextStyle() == QStringLiteral("color: #2e7d32;"),
          "success style is a complete stylesheet");
    check(uitokens::statusTextStyle(true) == uitokens::successTextStyle(),
          "status true maps to success");
    check(uitokens::statusTextStyle(false) == uitokens::errorTextStyle(),
          "status false maps to error");

    std::printf("%s: uitokens %d checks, %d failures\n",
                failures ? "FAIL" : "PASS", checks, failures);
    return failures ? 1 : 0;
}
