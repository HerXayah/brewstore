// SPDX-License-Identifier: MIT
#include "manifest.h"

#include <stdlib.h>

int hb_list_reserve(HbPackageList* list, int capacity) {
    if (!list || capacity < 0 || capacity > HB_PACKAGES_SANITY_MAX)
        return -1;
    if (capacity <= list->capacity)
        return 0;
    int next = list->capacity > 0 ? list->capacity : 64;
    while (next < capacity) {
        if (next > HB_PACKAGES_SANITY_MAX / 2) {
            next = HB_PACKAGES_SANITY_MAX;
            break;
        }
        next *= 2;
    }
    if (next < capacity)
        return -1;
    HbPackage* items = realloc(list->items, sizeof(*items) * (size_t)next);
    if (!items)
        return -1;
    list->items = items;
    list->capacity = next;
    return 0;
}

int hb_list_push(HbPackageList* list, const HbPackage* package) {
    if (!list || !package || list->count >= HB_PACKAGES_SANITY_MAX)
        return -1;
    if (hb_list_reserve(list, list->count + 1) != 0)
        return -1;
    list->items[list->count++] = *package;
    return 0;
}

void hb_list_free(HbPackageList* list) {
    if (!list)
        return;
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}
