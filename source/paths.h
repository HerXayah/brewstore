// SPDX-License-Identifier: MIT
// Where brewstore keeps its files on the SD card, and its fixed URLs.
#pragma once

#define BREWSTORE_ROOT "sdmc:/brewstore"
#define LEGACY_BREWSTORE_ROOT "sdmc:/switch/brewstore"
#define CACHE_DIR BREWSTORE_ROOT "/cache"
#define ICON_DIR CACHE_DIR "/icons"
#define ASSET_CACHE_DIR CACHE_DIR "/assets"
#define REPO_CACHE_DIR CACHE_DIR "/repos"
#define REPOS_PATH BREWSTORE_ROOT "/repos.json"
#define TEST_REPO_PATH BREWSTORE_ROOT "/test-repo.json"
#define INSTALLED_DIR BREWSTORE_ROOT "/installed"
#define README_DIR CACHE_DIR "/readme"
#define SETTINGS_PATH BREWSTORE_ROOT "/settings.json"
#define SHORTCUTS_PATH "sdmc:/switch/shortcuts.txt"
/* When the catalogues were last downloaded, as seconds since the epoch. The
 * public catalogue is regenerated every 8 hours; opening brewstore downloads
 * them again once they are 7 hours 30 minutes old. */
#define CATALOG_STAMP_PATH CACHE_DIR "/catalog.updated"
/* brewstore's hbmenu fork (1337.x) shows the apps listed in shortcuts.txt,
 * wherever they are installed. Stock hbmenu shows only sdmc:/switch, so with
 * it apps install there and shortcuts.txt is not written. */
#define HBMENU_PATH "sdmc:/hbmenu.nro"
#define HBMENU_FORK_VERSION "1337."
#define STOCK_HBMENU_WARNED BREWSTORE_ROOT "/stock-hbmenu.warned"
#define CATALOG_MAX_AGE (7 * 60 * 60 + 30 * 60)
#define DEFAULT_REPO_URL "https://raw.githubusercontent.com/HerXayah/brewstore-repo/main/catalog.json"
#define LEGACY_DEFAULT_REPO_URL "https://raw.githubusercontent.com/HerXayah/brewstore-repo/main/packages.json"
#define ASSET_URL_BASE "https://raw.githubusercontent.com/HerXayah/brewstore/main/assets/"
