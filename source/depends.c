// SPDX-License-Identifier: MIT
#include "depends.h"

#include <stdio.h>
#include <strings.h>

const HbPackage* depends_find(const HbPackageList* catalog, const char* appid) {
    if (!appid || !appid[0])
        return NULL;
    for (int i = 0; i < catalog->count; i++) {
        if (catalog->items[i].appid[0] && strcasecmp(catalog->items[i].appid, appid) == 0)
            return &catalog->items[i];
    }
    return NULL;
}

typedef struct {
    const HbPackageList* catalog;
    bool (*needs_install)(const HbPackage* package, void* user);
    void* user;
    const HbPackage* seen[DEPENDS_PLAN_MAX * 4];
    int seen_count;
    const HbPackage** out;
    int count;
    int max;
    char* missing;
    size_t missing_size;
} Plan;

static bool seen(const Plan* plan, const HbPackage* package) {
    for (int i = 0; i < plan->seen_count; i++) {
        if (plan->seen[i] == package)
            return true;
    }
    return false;
}

/* Depth-first: a package's dependencies are listed before it. A package is
 * marked seen when entered, so a cycle back to it is cut. */
static int visit(Plan* plan, const HbPackage* package) {
    for (int i = 0; i < package->depends_count; i++) {
        const HbPackage* dependency = depends_find(plan->catalog, package->depends[i]);
        if (!dependency) {
            if (plan->missing && plan->missing_size)
                snprintf(plan->missing, plan->missing_size, "%s", package->depends[i]);
            return -1;
        }
        if (seen(plan, dependency))
            continue;
        if (plan->seen_count >= (int)(sizeof(plan->seen) / sizeof(plan->seen[0])))
            return -1;
        plan->seen[plan->seen_count++] = dependency;
        if (visit(plan, dependency) != 0)
            return -1;
        if (plan->needs_install(dependency, plan->user)) {
            if (plan->count >= plan->max)
                return -1;
            plan->out[plan->count++] = dependency;
        }
    }
    return 0;
}

int depends_plan(const HbPackage* package, const HbPackageList* catalog,
                 bool (*needs_install)(const HbPackage* package, void* user), void* user,
                 const HbPackage** out, int max, char* missing, size_t missing_size) {
    Plan plan = { .catalog = catalog, .needs_install = needs_install, .user = user,
                  .out = out, .max = max, .missing = missing, .missing_size = missing_size };
    if (missing && missing_size)
        missing[0] = '\0';
    plan.seen[plan.seen_count++] = package;
    return visit(&plan, package) == 0 ? plan.count : -1;
}
