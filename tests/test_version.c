#include "version.h"

#include <stdio.h>

int main(void) {
    static const struct {
        const char* candidate;
        const char* installed;
        int newer;
    } cases[] = {
        {"ounce-3.4.1", "ounce-3.4.0", 1},   /* tag with a project prefix (ouncebrew/SDL) */
        {"ounce-3.4.10", "ounce-3.4.9", 1},
        {"ounce-3.4.0", "ounce-3.4.1", 0},
        {"20261215", "20261201.1", 1},       /* kaiHEN's date versions */
        {"20261201.2", "20261201.1", 1},
        {"20261201", "20261201.1", 0},
        {"v1.10.0", "v1.2.0", 1},
        {"1.0.0", "1.0.0-rc1", 1},
        {"1.0.0-rc1", "1.0.0", 0},
        {"version-x", "1.0", 0},
        {"latest", "1.0", 0},
    };
    int failures = 0;
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const int newer = version_is_newer(cases[i].candidate, cases[i].installed);
        if (newer != cases[i].newer) {
            fprintf(stderr, "FAIL %s newer than %s: got %d\n", cases[i].candidate,
                    cases[i].installed, newer);
            failures++;
        } else {
            printf("PASS %s vs %s\n", cases[i].candidate, cases[i].installed);
        }
    }
    return failures ? 1 : 0;
}
