#include "depends.h"

#include <stdio.h>
#include <string.h>

static int failures;

static void check(int condition, const char* test) {
    if (!condition) {
        fprintf(stderr, "FAIL %s\n", test);
        failures++;
    } else {
        printf("PASS %s\n", test);
    }
}

static HbPackage packages[6];
static HbPackageList catalog = { packages, 6, 6 };

static void define(int index, const char* name, const char* appid) {
    memset(&packages[index], 0, sizeof(packages[index]));
    strcpy(packages[index].name, name);
    strcpy(packages[index].appid, appid);
}

static void depend(int index, const char* appid) {
    strcpy(packages[index].depends[packages[index].depends_count++], appid);
}

/* Packages in this set count as installed and current. */
static bool installed[6];

static bool needs_install(const HbPackage* package, void* user) {
    (void)user;
    return !installed[package - packages];
}

#define A "aaaaaaaaaaaaaaaa"
#define B "bbbbbbbbbbbbbbbb"
#define C "cccccccccccccccc"
#define D "dddddddddddddddd"
#define E "eeeeeeeeeeeeeeee"
#define F "ffffffffffffffff"

int main(void) {
    define(0, "a", A);
    define(1, "b", B);
    define(2, "c", C);
    define(3, "d", D);
    define(4, "e", E);
    define(5, "f", F);
    const HbPackage* plan[DEPENDS_PLAN_MAX];
    char missing[17];

    /* a -> b -> c: c first, then b. */
    depend(0, B);
    depend(1, C);
    int count = depends_plan(&packages[0], &catalog, needs_install, NULL, plan,
                             DEPENDS_PLAN_MAX, missing, sizeof(missing));
    check(count == 2 && plan[0] == &packages[2] && plan[1] == &packages[1],
          "chain installs deepest first");

    /* Diamond a -> b, a -> d, b -> c, d -> c: c once. */
    depend(0, D);
    depend(3, C);
    count = depends_plan(&packages[0], &catalog, needs_install, NULL, plan,
                         DEPENDS_PLAN_MAX, missing, sizeof(missing));
    check(count == 3 && plan[0] == &packages[2] && plan[1] == &packages[1] &&
              plan[2] == &packages[3],
          "shared dependency listed once");

    /* Cycle e -> f -> e: f only, never e itself. */
    depend(4, F);
    depend(5, E);
    count = depends_plan(&packages[4], &catalog, needs_install, NULL, plan,
                         DEPENDS_PLAN_MAX, missing, sizeof(missing));
    check(count == 1 && plan[0] == &packages[5], "cycle cut where it closes");

    /* b installed, but c (which b needs) is not: c still listed. */
    installed[1] = true;
    count = depends_plan(&packages[0], &catalog, needs_install, NULL, plan,
                         DEPENDS_PLAN_MAX, missing, sizeof(missing));
    check(count == 2 && plan[0] == &packages[2] && plan[1] == &packages[3],
          "installed dependency followed, not reinstalled");
    installed[1] = false;

    /* Unknown APPID. */
    depend(2, "0000000000000000");
    count = depends_plan(&packages[0], &catalog, needs_install, NULL, plan,
                         DEPENDS_PLAN_MAX, missing, sizeof(missing));
    check(count == -1 && strcmp(missing, "0000000000000000") == 0, "unknown APPID reported");

    /* Plan larger than the room given. */
    packages[2].depends_count = 0;
    count = depends_plan(&packages[0], &catalog, needs_install, NULL, plan, 1, missing,
                         sizeof(missing));
    check(count == -1 && missing[0] == '\0', "plan over max rejected");

    check(depends_find(&catalog, "BBBBBBBBBBBBBBBB") == &packages[1] &&
              depends_find(&catalog, "") == NULL,
          "find by APPID ignores case");

    if (failures)
        fprintf(stderr, "%d test(s) failed\n", failures);
    else
        printf("all tests passed\n");
    return failures ? 1 : 0;
}
